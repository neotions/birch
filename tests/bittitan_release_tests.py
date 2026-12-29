"""Offline Bit Titans workflow tests. No registry, itch.io or GitHub credentials."""
import contextlib
import fnmatch
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import bittitan_release as bt

SHA = "a" * 40
OTHER = "b" * 40
IMAGE = bt.IMAGE + "@sha256:" + "1" * 64
VERSION = "0.23.0"
ENGINE = "0.8.1"
SETTINGS = dict(address="example.org:1234", client_id="1", fingerprint="A" * 43)


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.enterContext(contextlib.chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.enterContext(patch.dict(os.environ, {
            "ENGINE_VERSION": ENGINE,
            "BITTITAN_MULTIPLAYER_JSON": json.dumps(SETTINGS),
            "BITTITAN_022_PRODUCTION_FINGERPRINT": SETTINGS["fingerprint"],
            "GITHUB_SHA": SHA, "GITHUB_REPOSITORY": bt.REPO, "GITHUB_EVENT_NAME": "push",
            "GITHUB_REF": "refs/heads/main", "GITHUB_OUTPUT": "output", "GITHUB_RUN_ID": "101",
            "GITHUB_RUN_ATTEMPT": "1", "VERSION": VERSION, "ITCH_TARGET": "mock:windows",
        }))
        self.enterContext(patch.object(bt, "run", side_effect=self.command))
        self.butler = self.enterContext(patch.object(bt.subprocess, "run"))
        self.run_info = dict(event="push", head_branch="main", head_sha=SHA, path=bt.WORKFLOW,
                             conclusion="success", status="completed", id=101, run_attempt=1,
                             head_repository={"full_name": bt.REPO})
        self.head = SHA
        self.image = IMAGE
        self.releases = {}
        self.writes = []
        self.signed = set()
        self.tag = bt.prerelease(SHA)
        self.path = bt.archive(VERSION)
        bt.DIST.mkdir()
        self.client()

    def client(self, extra=None):
        with zipfile.ZipFile(self.path, "w") as z:
            for name in ["bittitan.exe", "bittitan_accounts.exe", "README.md", "LICENSE",
                         ".itch.toml", "THIRD_PARTY_NOTICES.md", "bittitan-foundry-assets/scene.frag.spv"]:
                z.writestr(name, b"fixture")
            z.writestr("bittitan-multiplayer.json", json.dumps(SETTINGS))
            if extra:
                z.writestr(extra, b"unexpected")
        Path(str(self.path) + ".sha256").write_text(f"{bt.digest(self.path)}  {self.path.name}\n")

    def command(self, *args, missing=None):
        if args[:2] == ("docker", "run"):
            return VERSION
        if args[:3] == ("docker", "manifest", "inspect"):
            return None
        if args[:3] == ("docker", "image", "inspect"):
            labels = {"org.opencontainers.image.revision": os.environ["GITHUB_SHA"],
                      "org.opencontainers.image.version": VERSION,
                      "org.birch.engine.version": ENGINE}
            return json.dumps([dict(Id="local", Config=dict(Labels=labels), RepoDigests=[self.image])])
        if args[0] == "docker":
            self.assertIn(args[1], ["pull", "tag", "push"])
            self.assertIn(":sha-" + os.environ["GITHUB_SHA"], args[-1])
            return ""
        if args[:2] == ("gh", "api"):
            path = args[2].removeprefix(f"repos/{bt.REPO}/")
            if path == "git/ref/heads/" + bt.BRANCH:
                return json.dumps(dict(object=dict(sha=self.head)))
            if path.startswith("git/ref/tags/"):
                tag = path.removeprefix("git/ref/tags/")
                if tag not in self.releases or self.releases[tag]["isDraft"]:
                    return None
                return json.dumps(dict(object=dict(sha=self.releases[tag]["targetCommitish"])))
            self.assertEqual(path, "actions/runs/101/attempts/1")
            return json.dumps(self.run_info)
        if args[:3] == ("gh", "attestation", "verify"):
            self.assertEqual(args[args.index("--source-digest") + 1], SHA)
            self.assertIn(bt.REPO + "/" + bt.WORKFLOW, args)
            bt.require(bt.digest(bt.RECORD) in self.signed, "Invalid attestation")
            return ""
        self.assertEqual(args[:2], ("gh", "release"))
        verb, tag = args[2:4]
        data = self.releases.get(tag)
        if verb == "view":
            if data is None:
                return None
            return json.dumps(dict(data, assets=[dict(name=n) for n in data["assets"]]))
        if verb == "download":
            pattern = args[args.index("--pattern") + 1] if "--pattern" in args else "*"
            for name, content in data["assets"].items():
                if fnmatch.fnmatch(name, pattern):
                    (Path(args[5]) / name).write_bytes(content)
            return ""
        self.writes.append((verb, tag))
        if verb == "create":
            self.assertIsNone(data)
            self.releases[tag] = dict(isDraft=True, isPrerelease="--prerelease=true" in args,
                                      targetCommitish=args[args.index("--target") + 1], assets={})
        elif verb == "upload":
            if "--clobber" in args:
                self.assertEqual(args[4:], (bt.RECORD, "--clobber"))
                self.assertTrue(data["isDraft"])
                self.assertTrue(data["isPrerelease"])
            for path in (arg for arg in args[4:] if arg != "--clobber"):
                if "--clobber" not in args:
                    self.assertNotIn(path.name, data["assets"])
                data["assets"][path.name] = path.read_bytes()
        elif verb == "edit":
            self.assertIn("--latest=false" if data["isPrerelease"] else "--latest=true", args)
            data["isDraft"] = False
        else:
            self.fail(args)
        return ""

    def build(self):
        bt.main("prepare")
        self.signed.add(bt.digest(bt.RECORD))
        self.record = json.loads(bt.RECORD.read_text())
        self.stable = bt.stable_tag(self.record)
        bt.main("prerelease")
        self.assertEqual(set(self.releases), {self.tag})
        self.butler.assert_not_called()
        os.environ["GITHUB_REF"] = "refs/heads/" + bt.BRANCH
        self.writes.clear()

    def promote(self):
        # Each promotion is a fresh runner without the original Actions artifacts.
        with tempfile.TemporaryDirectory() as temp, contextlib.chdir(temp):
            bt.main("verify")
            if Path("output").exists():
                bt.main("itch")
                bt.main("stable")

    def test_engine_mismatch_blocks_publication(self):
        os.environ["ENGINE_VERSION"] = "0.8.0"
        with self.assertRaisesRegex(SystemExit, "Wrong Birch image version"):
            bt.main("prepare")
        self.assertFalse(bt.RECORD.exists())
        self.assertFalse(self.releases)

    def test_promote_and_repeat(self):
        self.build()
        self.assertEqual(self.record["engine_version"], ENGINE)
        self.promote()
        self.assertEqual(self.releases[self.stable]["assets"][self.path.name], self.path.read_bytes())
        self.writes.clear()
        self.promote()
        self.butler.assert_called_once()
        self.assertIn("--if-changed", self.butler.call_args.args[0])
        self.assertFalse(self.writes)

    def test_failed_upload_resumes_draft(self):
        self.build()
        with patch.object(bt, "run", side_effect=lambda *a, **kw: (
                bt.require(False, "Interrupted") if a[:3] == ("gh", "release", "edit")
                else self.command(*a, **kw))):
            with self.assertRaisesRegex(SystemExit, "Interrupted"):
                self.promote()
        self.assertTrue(self.releases[self.stable]["isDraft"])
        self.writes.clear()
        self.promote()
        self.assertEqual(self.writes, [("edit", self.stable)])

    def test_no_writes_on_mismatch(self):
        self.build()
        data = self.releases[self.tag]
        for obj, changes in [
            (self.run_info, dict(status="queued", conclusion=None)),
            (self.run_info, dict(conclusion="failure")), (self.run_info, dict(head_sha=OTHER)),
            (self.run_info, dict(head_branch="feature")), (self.run_info, dict(event="pull_request")),
            (self.run_info, dict(path="other.yml")), (data, dict(isDraft=True)),
            (data, dict(targetCommitish=OTHER)), (data["assets"], {self.path.name: b"modified"}),
            (data["assets"], {bt.RECORD.name: b"changed"}),
            (os.environ, dict(BITTITAN_MULTIPLAYER_JSON=json.dumps(dict(SETTINGS, address="new")))),
            (os.environ, dict(GITHUB_SHA=OTHER)), (os.environ, dict(GITHUB_EVENT_NAME="pull_request")),
        ]:
            with self.subTest(changes=changes), patch.dict(obj, changes), self.assertRaises(SystemExit):
                self.promote()
        with patch.object(self, "image", IMAGE + "0"), self.assertRaises(SystemExit):
            self.promote()
        with patch.object(self, "head", OTHER), self.assertRaises(SystemExit):
            self.promote()
        self.releases.clear()
        with self.assertRaises(SystemExit):
            self.promote()
        self.assertFalse(self.writes)
        self.butler.assert_not_called()

    def test_server_and_private_files_rejected(self):
        for extra in ("bittitan_host.exe", "private/identity", "third_party/go/../LICENSE"):
            self.client(extra)
            with self.assertRaises(SystemExit):
                bt.main("prepare")
        self.assertFalse(self.writes)

    def test_same_version_two_independent_commits(self):
        with patch.dict(os.environ, GITHUB_SHA=OTHER, GITHUB_RUN_ID="102"):
            bt.main("prepare")
            newer = json.loads(bt.RECORD.read_text())
            bt.main("prerelease")
        bt.main("prepare")
        older = json.loads(bt.RECORD.read_text())
        bt.main("prerelease")
        self.assertNotEqual(bt.stable_tag(newer), bt.stable_tag(older))
        self.assertEqual(set(self.releases), {self.tag, bt.prerelease(OTHER)})
        for record in (older, newer):
            data = self.releases[bt.prerelease(record["sha"])]
            self.assertEqual(json.loads(data["assets"][bt.RECORD.name]), record)

    def test_resume_main_draft_on_new_attempt(self):
        self.build()
        os.environ.update(GITHUB_REF="refs/heads/main", GITHUB_RUN_ATTEMPT="2")
        self.releases[self.tag]["isDraft"] = True
        bt.main("prepare")
        bt.main("prerelease")
        self.assertEqual(self.writes, [("upload", self.tag), ("edit", self.tag)])
        assets = self.releases[self.tag]["assets"]
        self.assertEqual(json.loads(assets[bt.RECORD.name])["attempt"], 2)
        os.environ["GITHUB_RUN_ATTEMPT"] = "3"
        bt.main("prepare")
        self.writes.clear()
        with self.assertRaisesRegex(SystemExit, "Conflicting"):
            bt.main("prerelease")
        self.assertFalse(self.writes)

    def test_branch_moved_between_verification_and_upload(self):
        self.build()
        with tempfile.TemporaryDirectory() as temp, contextlib.chdir(temp):
            bt.main("verify")
            self.head = OTHER
            with self.assertRaisesRegex(SystemExit, "branch moved"):
                bt.main("itch")
            with self.assertRaisesRegex(SystemExit, "branch moved"):
                bt.main("stable")
        self.assertFalse(self.writes)
        self.butler.assert_not_called()


if __name__ == "__main__":
    unittest.main()
