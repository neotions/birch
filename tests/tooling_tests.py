#!/usr/bin/env python3
"""Portable workflow contracts. Runs without a compiler, display or downloads."""
from __future__ import annotations
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import bootstrap
import devtools
import package


class ToolingTests(unittest.TestCase):
    def test_package_keeps_local_notes_out_of_archive_and_provenance(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            staged = root / "staged"
            private = "docs/local-audit-fixture.md"
            untracked = "engine/untracked-fixture.cpp"
            for name in (*package.PUBLIC_DOCS, private, untracked, "engine/example.cpp", "app/graphics_lab.hpp"):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(name, encoding="utf-8")
            tracked = ("\0".join([*sorted(package.PUBLIC_DOCS), private, "engine/example.cpp"]) + "\0").encode()
            with patch.object(package.subprocess, "check_output", return_value=tracked):
                provenance = package.source_manifest(root)
            self.assertEqual(provenance["app/graphics_lab.hpp"], package.digest(root / "app/graphics_lab.hpp"))
            self.assertIn("engine/example.cpp", provenance)
            self.assertNotIn(untracked, provenance)
            self.assertNotIn(private, provenance)
            package.stage_public_docs(staged, root)
            (staged / "SOURCE-MANIFEST.json").write_text(json.dumps(provenance), encoding="utf-8")
            archive = root / "staged.zip"
            package.archive_package(staged, archive, 0)
            with zipfile.ZipFile(archive) as zipped:
                self.assertNotIn(f"staged/{private}", zipped.namelist())
                manifest = zipped.read("staged/SOURCE-MANIFEST.json").decode()
                self.assertNotIn(private, manifest)
                self.assertNotIn(package.digest(root / private), manifest)

    def test_platform_keys(self):
        for system, machine, expected in [("Windows", "AMD64", "windows-x86_64"), ("Windows", "x64", "windows-x86_64"), ("Darwin", "arm64", "macos-arm64"), ("Darwin", "x86_64", "macos-x86_64"), ("Linux", "aarch64", "linux-arm64")]:
            self.assertEqual(devtools.platform_key(system, machine), expected)

    def test_native_presets(self):
        self.assertEqual(devtools.default_preset("Windows"), "windows-release")
        self.assertEqual(devtools.default_preset("Darwin"), "release")
        for preset in devtools.PRESETS:
            self.assertIn(devtools.configuration(preset), ("Debug", "Release"))
        self.assertEqual(devtools.configuration("windows-debug"), "Debug")

    def test_all_supported_wheels_are_locked(self):
        lock = bootstrap.LOCK
        for key in ("windows-x86_64", "macos-arm64", "macos-x86_64", "linux-x86_64"):
            self.assertEqual({w["package"] for w in lock["tool_wheels"][key]}, {"cmake", "ninja", "clang-format"})
            for wheel in lock["tool_wheels"][key]:
                self.assertRegex(wheel["sha256"], "^[0-9a-f]{64}$")
                self.assertTrue(wheel["url"].startswith("https://files.pythonhosted.org/"))
                self.assertTrue(wheel["url"].endswith(wheel["file"]))

    def test_cached_archive_verified_offline(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "archive.bin"
            path.write_bytes(b"source")
            self.assertEqual(bootstrap.acquire("unused", path, hashlib.sha256(b"source").hexdigest(), True), path)
            with self.assertRaisesRegex(RuntimeError, "Checksum mismatch"):
                bootstrap.acquire("unused", path, "0" * 64, True)
            with self.assertRaisesRegex(RuntimeError, "Offline cache missing"):
                bootstrap.acquire("unused", path.with_suffix(".missing"), "0" * 64, True)

    def test_windows_executable_discovery_no_symlink(self):
        with tempfile.TemporaryDirectory(prefix="birch tools with spaces ") as temp:
            root = Path(temp)
            native = root / ".tools/python/cmake/data/bin/cmake.exe"
            native.parent.mkdir(parents=True)
            native.touch()
            self.assertEqual(devtools.tool("cmake", root, "Windows"), str(native))
            ninja = root / ".tools/python/Scripts/ninja.exe"
            ninja.parent.mkdir(parents=True)
            ninja.touch()
            self.assertEqual(devtools.tool("ninja", root, "Windows"), str(ninja))

    def test_formatter_prefers_native_binary_over_python_wrapper(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in (".tools/python/bin/clang-format", ".tools/python/clang_format/data/bin/clang-format"):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            self.assertEqual(devtools.tool("clang-format", root, "Linux"), str(root / ".tools/python/clang_format/data/bin/clang-format"))

    def test_nonlinux_environment_has_no_linux_overrides(self):
        for system in ("Windows", "Darwin"):
            env = devtools.native_environment(system=system, base={"PATH": "original", "VK_DRIVER_FILES": "chosen"})
            self.assertNotIn("LD_LIBRARY_PATH", env)
            self.assertNotIn("SDL_VIDEODRIVER", env)
            self.assertNotIn("MESA_SHADER_CACHE_DIR", env)
            self.assertEqual(env["VK_DRIVER_FILES"], "chosen")
            self.assertTrue(env["PATH"].endswith("original"))

    def test_software_gpu_flags_fail_clearly_on_other_os(self):
        for system in ("Windows", "Darwin"):
            with self.assertRaisesRegex(RuntimeError, "Linux-only"):
                devtools.native_environment(system=system, software=True)
            with self.assertRaisesRegex(RuntimeError, "Linux-only"):
                devtools.native_environment(system=system, offscreen=True)

    def test_linux_opt_in_gpu_environment(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            with self.assertRaisesRegex(RuntimeError, "optional Linux prefix"):
                devtools.native_environment(root=root, system="Linux", software=True)
            driver = root / ".tools/sysroot/usr/share/vulkan/icd.d/lvp_icd.json"
            driver.parent.mkdir(parents=True)
            driver.touch()
            env = devtools.native_environment(root=root, system="Linux", software=True, offscreen=True, base={})
            self.assertEqual(env["VK_DRIVER_FILES"], str(driver))
            self.assertEqual(env["SDL_VIDEODRIVER"], "offscreen")

    def test_command_arguments_and_failure_propagation(self):
        with patch("devtools.subprocess") as child:
            mocked = child.run
            devtools.run(["C:/path with spaces/tool.exe", "literal;not-shell", "a & b"])
            args, kw = mocked.call_args
            self.assertEqual(args[0], ["C:/path with spaces/tool.exe", "literal;not-shell", "a & b"])
            self.assertTrue(kw["check"])
            self.assertNotIn("shell", kw)
            mocked.side_effect = subprocess.CalledProcessError(7, "fixture")
            with self.assertRaises(subprocess.CalledProcessError):
                devtools.run(["/absolute/fixture"])

    def test_bare_commands_resolve_against_child_path_before_spawn(self):
        with patch("devtools.shutil.which", return_value="/native tools/cmake.exe") as which, patch("devtools.subprocess") as child:
            devtools.run(["cmake", "--version"])
            self.assertEqual(which.call_args.args, ("cmake",))
            self.assertIn("path", which.call_args.kwargs)
            self.assertEqual(child.run.call_args.args[0][0], str(Path("/native tools/cmake.exe").resolve()))
        with patch("devtools.shutil.which", return_value=None):
            with self.assertRaisesRegex(RuntimeError, "Command not found"):
                devtools.run(["nonexistent-birch-command"])

    def test_multi_config_manifest_executable(self):
        with tempfile.TemporaryDirectory(prefix="birch build with spaces ") as temp:
            build = Path(temp)
            binary = build / "Release/fabric.exe"
            binary.parent.mkdir()
            binary.touch()
            data = {"schemaVersion": 1, "configuration": "Release", "binaryDir": str(build), "executable": str(binary)}
            path = build / "birch-build-Release.json"
            path.write_text(json.dumps(data))
            self.assertEqual(devtools.executable(build, "Release"), binary)
            with self.assertRaisesRegex(RuntimeError, "metadata missing"):
                devtools.executable(build, "Debug")
            data["binaryDir"] = str(build / "elsewhere")
            path.write_text(json.dumps(data))
            with self.assertRaisesRegex(RuntimeError, "relocated"):
                devtools.executable(build, "Release")

    def test_manifest_rejects_missing_binary_and_version(self):
        with tempfile.TemporaryDirectory() as temp:
            build = Path(temp)
            data = {"schemaVersion": 1, "configuration": "Release", "binaryDir": str(build), "executable": str(build / "gone.exe")}
            path = build / "birch-build-Release.json"
            path.write_text(json.dumps(data))
            with self.assertRaisesRegex(RuntimeError, "Binary missing"):
                devtools.executable(build, "Release")
            data["schemaVersion"] = 2
            path.write_text(json.dumps(data))
            with self.assertRaisesRegex(RuntimeError, "Unsupported"):
                devtools.executable(build, "Release")

    def test_cache_values_preserve_equals_and_spaces(self):
        with tempfile.TemporaryDirectory() as temp:
            build = Path(temp)
            (build / "CMakeCache.txt").write_text("// note\n# note\nCMAKE_CXX_COMPILER:FILEPATH=C:/Program Files/MSVC/cl.exe\nX:STRING=a=b\n")
            values = devtools.cache_values(build)
            self.assertEqual(values["X"], "a=b")
            self.assertEqual(values["CMAKE_CXX_COMPILER"], "C:/Program Files/MSVC/cl.exe")

    def test_windows_and_mac_launchers(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            cmd = package.write_launcher(root, "Windows")
            self.assertEqual(cmd.name, "run-fabric.cmd")
            self.assertIn(b'"%~dp0fabric.exe"', cmd.read_bytes())
            self.assertIn(b'DisableDelayedExpansion', cmd.read_bytes())
            self.assertIn('@args', (root / "run-fabric.ps1").read_text())
            mac = package.write_launcher(root, "Darwin")
            self.assertEqual(mac.name, "run-fabric.command")
            self.assertIn('"$@"', mac.read_text())

    def test_posix_launcher_from_unrelated_directory(self):
        if os.name == "nt":
            self.skipTest("POSIX launcher executes on POSIX hosts; Windows launcher covered by package integration")
        with tempfile.TemporaryDirectory(prefix="birch launcher spaces ") as temp:
            root = Path(temp)
            fake = root / "fabric"
            fake.write_text('#!/bin/sh\nprintf "%s\\n" "$@"\n')
            fake.chmod(0o755)
            launcher = package.write_launcher(root, "Darwin")
            result = subprocess.check_output([str(launcher), "argument with spaces"], cwd=root.parent, text=True)
            self.assertEqual(result.splitlines(), ["--game", str(root / "games/fabric"), "argument with spaces"])

    def test_archive_formats_and_stable_bytes(self):
        with tempfile.TemporaryDirectory(prefix="birch archives ") as temp:
            root = Path(temp)
            source = root / "package"
            source.mkdir()
            (source / "a file.txt").write_bytes(b"payload")
            for extension in (".zip", ".tar.gz"):
                first, second = root / ("a" + extension), root / ("b" + extension)
                package.archive_package(source, first, 0)
                package.archive_package(source, second, 0)
                self.assertEqual(first.read_bytes(), second.read_bytes())
                if extension == ".zip":
                    with zipfile.ZipFile(first) as archive:
                        self.assertEqual(archive.read("package/a file.txt"), b"payload")
                        self.assertEqual(archive.getinfo("package/a file.txt").date_time[:3], (1980, 1, 1))
                else:
                    with tarfile.open(first) as archive:
                        self.assertEqual(archive.extractfile("package/a file.txt").read(), b"payload")

    def test_windows_presets_declare_multiconfig(self):
        presets = json.loads((devtools.ROOT / "CMakePresets.json").read_text())
        for name, config in (("windows-release", "Release"), ("windows-debug", "Debug")):
            self.assertTrue(any(p["name"] == name for p in presets["configurePresets"]))
            self.assertEqual(next(p for p in presets["buildPresets"] if p["name"] == name)["configuration"], config)
            self.assertEqual(next(p for p in presets["testPresets"] if p["name"] == name)["configuration"], config)


if __name__ == "__main__":
    unittest.main(verbosity=2)
