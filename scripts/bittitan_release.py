"""Publish a tested Bit Titans pair or promote it without rebuilding."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

REPO = "neotions/birch"
IMAGE = "ghcr.io/neotions/bittitan"
WORKFLOW = ".github/workflows/bittitan-main.yml"
BRANCH = "Release/Bit-Titans/Windows"
DIST = Path("dist")
RECORD = DIST / "bittitan-build.json"


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def run(*args, missing=None):
    result = subprocess.run(args, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        if missing and re.search(missing, result.stderr, re.I):
            return None
        raise SystemExit(f"{args[0]} {args[1]} failed: {result.stderr or result.stdout}")
    return result.stdout.strip()


def api(path, *, optional=False):
    result = run("gh", "api", f"repos/{REPO}/{path}", missing=r"HTTP 404\b" if optional else None)
    return None if result is None else json.loads(result)


def check_head(sha):
    require(api(f"git/ref/heads/{BRANCH}")["object"]["sha"] == sha, "Release branch moved")


def check_run(record):
    run_id = record["run"]
    attempt = record["attempt"]
    require(type(run_id) is int and type(attempt) is int, "Invalid build run")
    info = api(f"actions/runs/{run_id}/attempts/{attempt}")
    expected = dict(event="push", head_branch="main", head_sha=record["sha"], path=WORKFLOW,
                    conclusion="success", status="completed", run_attempt=attempt, id=run_id)
    require(all(info.get(k) == v for k, v in expected.items())
            and info["head_repository"]["full_name"] == REPO, "No successful matching main build")


def archive(version):
    require(re.fullmatch(r"\d+\.\d+\.\d+(?:\.\d+)?", version), "Unexpected version")
    return DIST / f"BitTitan-{version}-windows-x64.zip"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_client(version, *, extract=False):
    path = archive(version)
    checksum = digest(path)
    require(Path(f"{path}.sha256").read_text().strip() == f"{checksum}  {path.name}", "Bad ZIP checksum")
    settings = json.loads(os.environ["BITTITAN_MULTIPLAYER_JSON"])
    pin = os.environ["BITTITAN_022_PRODUCTION_FINGERPRINT"]
    require(set(settings) == {"address", "client_id", "fingerprint"}
            and re.fullmatch(r"[A-Za-z0-9_-]{43}", pin) and settings["fingerprint"] == pin,
            "Invalid public settings")
    with zipfile.ZipFile(path) as z:
        names = set(z.namelist())
        required = {"bittitan.exe", "bittitan_accounts.exe", "bittitan-multiplayer.json",
                    ".itch.toml", "LICENSE", "THIRD_PARTY_NOTICES.md", "README.md"}
        require(required <= names and len(names) == len(z.namelist())
                and any(n.startswith("bittitan-foundry-assets/") for n in names), "Incomplete client")
        for name in names - required:
            require(re.fullmatch(r"bittitan-foundry-assets/[\w-]+\.(png|wav|(vert|frag)\.spv)|"
                                 r"third_party/(dependencies\.lock\.json|licenses/[\w-]+\.txt|"
                                 r"go/([\w.-]+/)*(LICENSE|NOTICE|GO-LICENSE\.txt))", name)
                    and ".." not in name.split("/"), f"Unexpected client file: {name}")
        require(json.loads(z.read("bittitan-multiplayer.json")) == settings, "Public settings changed")
        if extract:
            Path("client").mkdir()
            z.extractall("client")
    public = json.dumps(settings, sort_keys=True).encode()
    return dict(zip=path.name, sha256=checksum, settings_sha256=hashlib.sha256(public).hexdigest())


def check_labels(info, sha, version, engine):
    labels = info["Config"]["Labels"]
    require(labels["org.opencontainers.image.revision"] == sha, "Wrong image revision")
    require(labels["org.opencontainers.image.version"] == version, "Wrong Bit Titans image version")
    require(labels["org.birch.engine.version"] == engine, "Wrong Birch image version")


def registry_image(sha, version, engine, *, publish=False):
    tag = f"{IMAGE}:sha-{sha}"
    if publish:
        tested = json.loads(run("docker", "image", "inspect", "bittitan:tested"))[0]
        check_labels(tested, sha, version, engine)
        local = tested["Id"]
        # Avoid replacing an existing tag, including after an interrupted publication.
        existing = run("docker", "manifest", "inspect", tag,
                       missing=r"manifest unknown|no such manifest|name unknown")
        if existing is None:
            run("docker", "tag", "bittitan:tested", tag)
            run("docker", "push", tag)
    run("docker", "pull", tag)
    info = json.loads(run("docker", "image", "inspect", tag))[0]
    if publish:
        require(info["Id"] == local, "Existing registry image differs from the tested image")
    check_labels(info, sha, version, engine)
    refs = [ref for ref in info["RepoDigests"] if ref.startswith(IMAGE + "@")]
    require(len(refs) == 1 and re.fullmatch(re.escape(IMAGE) + r"@sha256:[a-f0-9]{64}", refs[0]),
            "Expected one registry digest")
    return refs[0]


def prepare(sha):
    version = os.environ["VERSION"]
    engine = os.environ["ENGINE_VERSION"]
    require(re.fullmatch(r"\d+\.\d+\.\d+", engine), "Unexpected Birch version")
    client = check_client(version)
    require(run("docker", "run", "--rm", "--network", "none", "bittitan:tested", "--version") == version,
            "Server and Windows versions differ")
    record = dict(repository=REPO, sha=sha, version=version, run=int(os.environ["GITHUB_RUN_ID"]),
                  attempt=int(os.environ["GITHUB_RUN_ATTEMPT"]), engine_version=engine,
                  image=registry_image(sha, version, engine, publish=True),
                  **client)
    RECORD.write_text(json.dumps(record, indent=2) + "\n")


def prerelease(sha):
    return f"bit-titans-main-{sha}"


def stable_tag(record):
    return f"bit-titans-v{record['version']}-windows-{record['sha'][:12]}"


def release(tag, sha, *, preview):
    ref = api(f"git/ref/tags/{tag}", optional=True)
    if ref:
        require(ref["object"]["sha"] == sha, f"Conflicting tag {tag}")
    raw = run("gh", "release", "view", tag, "--json", "isDraft,isPrerelease,targetCommitish,assets",
              missing=r"release not found")
    if raw is None:
        return None
    data = json.loads(raw)
    require(data["isPrerelease"] == preview, "Unexpected release type")
    if data["isDraft"]:
        require(data["targetCommitish"] == sha, "Conflicting draft target")
    else:
        require(ref, "Missing release tag")
    return data


def assets(record, preview):
    path = archive(record["version"])
    files = [path, Path(f"{path}.sha256")]
    return files + [RECORD] if preview else files


def remaining(tag, data, files):
    """Resume matching drafts without modifying published assets."""
    if data is None:
        return files
    names = {asset["name"] for asset in data["assets"]}
    require(names <= {p.name for p in files}, "Unexpected release assets")
    if names:
        with tempfile.TemporaryDirectory() as tmp:
            run("gh", "release", "download", tag, "--dir", tmp)
            for path in files:
                if path.name in names:
                    remote = Path(tmp) / path.name
                    if digest(remote) == digest(path):
                        continue
                    # A failed publish may have uploaded its signed record before
                    # the draft was made public. Only the run attempt may change.
                    if data["isDraft"] and path == RECORD:
                        previous = json.loads(remote.read_text())
                        current = json.loads(path.read_text())
                        if previous["attempt"] < current["attempt"] and dict(
                                previous, attempt=current["attempt"]) == current:
                            names.remove(path.name)
                            continue
                    raise SystemExit(f"Conflicting {path.name}")
    pending = [p for p in files if p.name not in names]
    require(data["isDraft"] or not pending, "Incomplete published release")
    return pending


def publish_release(record, *, preview):
    sha, version = record["sha"], record["version"]
    tag = prerelease(sha) if preview else stable_tag(record)
    data = release(tag, sha, preview=preview)
    files = assets(record, preview)
    pending = remaining(tag, data, files)
    if data and not data["isDraft"]:
        print(f"Already published {tag}")
        return

    def write(*args):
        if not preview:
            check_head(sha)
        run("gh", "release", *args)

    if not data:
        link = f"https://github.com/{REPO}/actions/runs/{record['run']}"
        notes = (f"Bit Titans {version} on Birch {record['engine_version']}. "
                 f"Extract the full ZIP and run bittitan.exe. [Build {sha}]({link})\n\n"
                 f"Server image `{record['image']}`")
        if not preview:
            notes += f"\n\n[Prerelease](https://github.com/{REPO}/releases/tag/{prerelease(sha)})"
        write("create", tag, "--draft", "--target", sha, f"--prerelease={str(preview).lower()}",
              "--title", f"Bit Titans {version} Windows x64 ({sha[:12]})", "--notes", notes)
    if pending:
        if data and RECORD in pending and any(a["name"] == RECORD.name for a in data["assets"]):
            write("upload", tag, RECORD, "--clobber")
            pending.remove(RECORD)
        if pending:
            write("upload", tag, *pending)
    require(not remaining(tag, release(tag, sha, preview=preview), files), "Incomplete draft")
    write("edit", tag, "--draft=false", f"--latest={str(not preview).lower()}")


def verify(sha):
    check_head(sha)
    tag = prerelease(sha)
    data = release(tag, sha, preview=True)
    require(data and not data["isDraft"], "Missing completed main prerelease for this commit")
    DIST.mkdir()
    run("gh", "release", "download", tag, "--dir", DIST, "--pattern", RECORD.name)
    run("gh", "attestation", "verify", RECORD, "--repo", REPO, "--signer-workflow", f"{REPO}/{WORKFLOW}",
        "--source-ref", "refs/heads/main", "--source-digest", sha, "--deny-self-hosted-runners")
    record = json.loads(RECORD.read_text())
    require(record["repository"] == REPO and record["sha"] == sha, "Wrong build record")
    check_run(record)
    files = assets(record, True)
    require({a["name"] for a in data["assets"]} == {p.name for p in files}, "Wrong prerelease assets")
    run("gh", "release", "download", tag, "--dir", DIST, "--pattern", "*.zip*")
    require(record["image"] == registry_image(sha, record["version"], record["engine_version"]),
            "Registry digest changed")
    # Verify the signed hash before unpacking anything.
    require(digest(files[0]) == record["sha256"], "ZIP differs from signed record")
    client = check_client(record["version"], extract=True)
    require(all(record[k] == v for k, v in client.items()), "Client differs from signed record")
    stable = stable_tag(record)
    existing = release(stable, sha, preview=False)
    remaining(stable, existing, assets(record, False))
    if not existing or existing["isDraft"]:
        with open(os.environ["GITHUB_OUTPUT"], "a") as out:
            print("publish=true", file=out)
    else:
        print(f"Already published {stable}. Leaving both channels unchanged.")


def main(command):
    sha = os.environ["GITHUB_SHA"]
    require(re.fullmatch("[a-f0-9]{40}", sha) and os.environ["GITHUB_REPOSITORY"] == REPO,
            "Unexpected source")
    branch = "main" if command in ("prepare", "prerelease") else BRANCH
    require(os.environ["GITHUB_EVENT_NAME"] == "push" and os.environ["GITHUB_REF"] == f"refs/heads/{branch}",
            "Unexpected trigger")
    if command == "prepare":
        prepare(sha)
    elif command == "verify":
        verify(sha)
    else:
        record = json.loads(RECORD.read_text())
        require(record["sha"] == sha, "Wrong commit")
        if command == "itch":
            check_head(sha)
            subprocess.run(["butler", "push", "client", os.environ["ITCH_TARGET"], "--userversion",
                            record["version"], "--if-changed"], check=True)
        elif command in ("stable", "prerelease"):
            publish_release(record, preview=command == "prerelease")
        else:
            raise SystemExit("Unknown command")


if __name__ == "__main__":
    main(sys.argv[1])
