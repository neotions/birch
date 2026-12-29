#!/usr/bin/env python3
"""Stage a Linux server from a headless build and the approved Windows packs."""

import argparse
import hashlib
import json
import os
import pathlib
import platform
import struct
import subprocess
import tarfile
import tempfile


PACKS = ("dangerous-cavern.birchpack", "cavern-vertical.birchpack")


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def add_file(archive, path, name):
    entry = archive.gettarinfo(path, arcname=name)
    entry.uid = entry.gid = 0
    entry.uname = entry.gname = ""
    entry.mtime = int(os.environ.get("SOURCE_DATE_EPOCH", "0"))
    entry.mode = 0o755 if path.name in {"dangerous_cavern_host", "dangerous_cavern_accounts"} else 0o644
    with path.open("rb") as stream:
        archive.addfile(entry, stream)


def verify_elf(path):
    with path.open("rb") as stream:
        header = stream.read(20)
    if not header.startswith(b"\x7fELF\x02\x01") or struct.unpack_from("<H", header, 18)[0] != 62:
        raise SystemExit(f"{path.name} is not an x86-64 Linux executable.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=pathlib.Path, required=True)
    parser.add_argument("--approved-packs", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--cross-candidate", action="store_true",
                        help="Package Linux ELF files from a cross-build for runtime qualification.")
    args = parser.parse_args()
    if not args.cross_candidate and (platform.system() != "Linux" or platform.machine() != "x86_64"):
        parser.error("Package the dedicated server on Linux x86-64.")
    root = pathlib.Path(__file__).resolve().parents[1]
    build = args.build.resolve()
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    if not {"BIRCH_SCOPE:STRING=dc", "BIRCH_SCOPE:STRING=active"}.intersection(cache):
        raise RuntimeError("Configure the dedicated build with -DBIRCH_SCOPE=dc before packaging.")
    release_root = args.out.resolve()
    release_root.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(prefix="cavern-install-") as temp:
        stage = pathlib.Path(temp)
        subprocess.run(
            [args.cmake, "--install", str(build), "--config", "Release",
             "--component", "DangerousCavernHost", "--prefix", str(stage)],
            check=True,
        )
        native = stage / "dangerous_cavern_host"
        accounts = stage / "dangerous_cavern_accounts"
        verify_elf(native)
        verify_elf(accounts)
        version = "0.22.0"
        if not args.cross_candidate and any(
                run(binary, "--game-id") != "dangerous_cavern" for binary in (native, accounts)):
            raise SystemExit("Expected a Dangerous Cavern host and account service.")
        if not args.cross_candidate and (version != run(native, "--version") or
                                         version != run(accounts, "--version")):
            raise SystemExit(f"The staged native host and Go service must both report {version}.")
        for name in PACKS:
            pack = stage / "world-packs" / name
            approved = args.approved_packs / name
            if digest(pack) != digest(approved):
                raise SystemExit(f"The staged world differs from the approved pack for {name}.")
        files = [entry for entry in sorted(stage.rglob("*")) if entry.is_file()]
        expected = {
            "dangerous_cavern_host", "dangerous_cavern_accounts", "engine/assets/world_items.lua",
            "HOSTING_LINUX.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "multiplayer.example.json",
            *(f"world-packs/{name}" for name in PACKS),
        }
        names = {entry.relative_to(stage).as_posix() for entry in files}
        if expected - names or any(name not in expected and not name.startswith("third_party/") for name in names):
            raise SystemExit("Unexpected or missing server package files.")
        manifest = json.dumps({
            "version": version,
            "birch": "0.8.0",
            "platform": "linux-x86_64",
            "qualification": "pending",
            "crossCompiled": args.cross_candidate,
            "packRevisions": {"brook": 16, "knockwater": 6},
            "sourceCommit": run("git", "-C", root, "rev-parse", "HEAD"),
            "sourceDirty": bool(run("git", "-C", root, "status", "--porcelain")),
            "files": {entry.relative_to(stage).as_posix(): digest(entry) for entry in files},
        }, indent=2) + "\n"
        manifest_path = stage / "BUILD.json"
        manifest_path.write_text(manifest, encoding="utf-8")
        name = f"Dangerous-Cavern-{version}-linux-x86_64-server"
        destination = release_root / f"{name}.tar.gz"
        checksum = release_root / f"{name}.tar.gz.sha256"
        if destination.exists() or checksum.exists():
            raise SystemExit("The private release destination already exists.")
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=release_root, prefix=".cavern-", delete=False) as pending:
                temporary = pathlib.Path(pending.name)
                with tarfile.open(fileobj=pending, mode="w:gz") as archive:
                    for entry in [*files, manifest_path]:
                        add_file(archive, entry, f"{name}/{entry.relative_to(stage).as_posix()}")
            os.link(temporary, destination)
            checksum.write_text(f"{digest(destination)}  {destination.name}\n", encoding="ascii")
        finally:
            if temporary is not None:
                temporary.unlink()
        print(destination)


if __name__ == "__main__":
    main()
