#!/usr/bin/env python3
"""Build, test and assemble a native Birch package. No upload or publication."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import gzip
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

from devtools import (ROOT, PRESETS, build_manifest, build_commands, cache_values, configuration,
                      default_preset, executable, native_environment, platform_key,
                      run, tool)

OUTPUT = ROOT / "build/package"
MARKER = ".birch-generated-package"
PUBLIC_DOCS = frozenset({
    "docs/PROJECT_DIRECTION.md",
    "docs/RELEASE_0_5_6.md",
    "docs/RELEASE_0_5_6_1.md",
    "docs/THIRD_PARTY_NOTICES.md",
})
SOURCE_ROOTS = {"app", "engine", "games", "scripts", "tests", "cmake", ".github", "third_party"}
SOURCE_ENTRY_POINTS = {"CMakeLists.txt", "CMakePresets.json", "README.md", "LICENSE", ".clang-format", ".gitignore"}

# Only these named inputs can enter local candidate provenance before they are tracked.
CANDIDATE_INPUTS = frozenset({
    "app/graphics_lab.hpp",
    "app/gullrock_hud.hpp",
    "engine/shaders/graphics.frag",
    "engine/shaders/graphics.frag.spv",
    "engine/shaders/graphics.vert",
    "engine/shaders/graphics.vert.spv",
    "engine/shaders/graphics_depth.frag",
    "engine/shaders/graphics_depth.frag.spv",
    "engine/shaders/graphics_filter_depth.frag.spv",
    "engine/shaders/scene_shadow.frag.spv",
    "games/birch_demo/gullrock_light.cpp",
    "games/birch_demo/gullrock_light.hpp",
    "games/birch_demo/gullrock_sky.hpp",
    "games/birch_demo/gullrock_visual.cpp",
    "games/birch_demo/gullrock_visual.hpp",
    "games/birch_demo/gullrock_weather.hpp",
    "games/birch_demo/rainwatch_bend.cpp",
    "games/birch_demo/rainwatch_bend.hpp",
    "games/birch_demo/rainwatch_visual.hpp",
    "games/dangerous_cavern/hart_pose.hpp",
    "tests/gullrock_tests.cpp",
    "tests/rainwatch_tests.cpp",
    "tests/wind_tests.cpp",
})


def digest(path: Path) -> str:
    result = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def capture(command: list[str], *, optional: bool = False) -> str:
    try:
        return subprocess.check_output(command, cwd=ROOT, text=True, stderr=subprocess.STDOUT,
                                       env=native_environment()).strip()
    except (OSError, subprocess.CalledProcessError) as exc:
        if optional:
            return (exc.output.strip() if isinstance(exc, subprocess.CalledProcessError) and exc.output else "unavailable")
        raise


def source_manifest(root: Path = ROOT) -> dict[str, str]:
    # Keep private notes out of the manifest. Additional untracked inputs
    # must be explicitly listed, even when inside an otherwise public tree.
    tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=root)
    result = {}
    for name in sorted((set(tracked.decode("utf-8").split("\0")) | CANDIDATE_INPUTS) - {""}):
        relative = Path(name)
        path = root / relative
        if (name in SOURCE_ENTRY_POINTS or name in PUBLIC_DOCS or relative.parts[0] in SOURCE_ROOTS) and path.is_file() and not path.is_symlink():
            result[name] = digest(path)
    return result


def stage_public_docs(package: Path, root: Path = ROOT) -> None:
    for name in sorted(PUBLIC_DOCS):
        target = package / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(root / name, target)


def source_is_modified(root: Path = ROOT) -> bool:
    # Do not distribute path names from the creator's working tree.
    if subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=root).strip():
        return True
    return bool(subprocess.check_output(
        ["git", "ls-files", "--others", "--", *sorted(CANDIDATE_INPUTS)], cwd=root
    ).strip())


def write_launcher(package: Path, system: str) -> Path:
    if system == "Windows":
        launcher = package / "run-fabric.cmd"
        # Keep delayed expansion disabled, preserving ! in directory names.
        launcher.write_bytes(b'@echo off\r\nsetlocal DisableDelayedExpansion\r\n"%~dp0fabric.exe" --game "%~dp0games\\fabric" %*\r\nexit /b %errorlevel%\r\n')
        (package / "run-fabric.ps1").write_text(
            '& (Join-Path $PSScriptRoot "fabric.exe") --game (Join-Path $PSScriptRoot "games/fabric") @args\nexit $LASTEXITCODE\n', encoding="utf-8")
    else:
        launcher = package / ("run-fabric.command" if system == "Darwin" else "run-fabric.sh")
        launcher.write_text('#!/bin/sh\nset -eu\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\nexec "$HERE/fabric" --game "$HERE/games/fabric" "$@"\n', encoding="utf-8")
        launcher.chmod(0o755)
    return launcher


def verify_package(package: Path, system: str, version: str) -> None:
    launcher = package / {"Windows": "run-fabric.cmd", "Darwin": "run-fabric.command"}.get(system, "run-fabric.sh")
    with tempfile.TemporaryDirectory(prefix="birch unrelated cwd ") as elsewhere:
        # On Windows the OS invokes .cmd through cmd.exe. Only fixed arguments
        # are used here; user-supplied content is never assembled as shell code.
        world = package / ("world_playtest.exe" if system == "Windows" else "world_playtest")
        version_output = subprocess.check_output(
            [str(world), "--version"], cwd=elsewhere, env=native_environment(), text=True
        ).strip()
        if version_output != f"Birch {version} | world playtest":
            raise RuntimeError(f"Packaged World Playtest has unexpected version: {version_output!r}")
        for relative in ("engine/assets/world_items.lua", "engine/assets/loon.wav", "games/birch_demo/audio/hit-confirm.wav", "games/birch_demo/audio/hit-critical.wav", "games/birch_demo/audio/wand-release.wav", "engine/shaders/scene_world_lighting.frag.spv"):
            if not (package / relative).is_file():
                raise RuntimeError(f"Packaged World Playtest asset missing: {relative}")
        run([str(launcher), "--validate", "--json"], cwd=Path(elsewhere))
        run([str(launcher), "--headless", "--ticks", "120"], cwd=Path(elsewhere))
        if system == "Windows":
            for scene, second in (("rainwatch-bend", "120"), ("gullrock-light", "60")):
                subprocess.run([str(world), "--" + scene, "--frames", "15", "--audio-off",
                                "--weather-second", second, "--capture", str(Path(elsewhere) / f"{scene}.bmp")],
                               cwd=elsewhere, env={**native_environment(), "SDL_VIDEO_DRIVER": "offscreen"},
                               check=True, timeout=120)


def archive_package(package: Path, destination: Path, epoch: int) -> None:
    if destination.suffix == ".zip":
        # ZIP timestamps have a 1980 lower bound and a two-second resolution.
        date = datetime.fromtimestamp(max(315532800, min(epoch, 4354819198)), timezone.utc)
        with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(package.rglob("*")):
                if path.is_file():
                    info = zipfile.ZipInfo((Path(package.name) / path.relative_to(package)).as_posix(), date.timetuple()[:6])
                    info.compress_type = zipfile.ZIP_DEFLATED
                    info.external_attr = (path.stat().st_mode & 0xFFFF) << 16
                    archive.writestr(info, path.read_bytes())
        return
    with destination.open("wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=epoch) as zipped:
            with tarfile.open(fileobj=zipped, mode="w", format=tarfile.PAX_FORMAT) as archive:
                for path in [package, *sorted(package.rglob("*"))]:
                    info = archive.gettarinfo(str(path), arcname=(Path(package.name) / path.relative_to(package)).as_posix())
                    info.uid = info.gid = 0
                    info.uname = info.gname = ""
                    info.mtime = epoch
                    if path.is_file():
                        with path.open("rb") as stream:
                            archive.addfile(info, stream)
                    else:
                        archive.addfile(info)


def unpack_and_verify(archive: Path, name: str, system: str, version: str) -> None:
    with tempfile.TemporaryDirectory(prefix="birch extracted package ") as temp:
        # Read only our freshly created archive. Both format writers above own
        # every member and cannot introduce user-provided traversal entries.
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as source:
                source.extractall(temp)
        else:
            with tarfile.open(archive) as source:
                source.extractall(temp, filter="data")
        package = Path(temp) / name
        for line in (package / "SHA256SUMS").read_text().splitlines():
            expected, relative = line.split("  ", 1)
            if digest(package / relative) != expected:
                raise RuntimeError(f"Archive checksum mismatch: {relative}")
        verify_package(package, system, version)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preset", choices=PRESETS, default=default_preset())
    parser.add_argument("--build-dir", type=Path, help="Existing CMake tree; requires --skip-build")
    parser.add_argument("--skip-build", action="store_true", help="Use the existing Release build; still rerun tests")
    parser.add_argument("--replace", action="store_true", help="Replace only this script's previously marked output")
    args = parser.parse_args()
    if configuration(args.preset) != "Release":
        parser.error("Distribution requires a Release preset")
    if args.build_dir and not args.skip_build:
        parser.error("--build-dir requires --skip-build")
    build = args.build_dir.resolve() if args.build_dir else ROOT / "build" / args.preset
    system = platform.system()
    if system not in ("Windows", "Darwin", "Linux"):
        raise RuntimeError(f"No package layout for {system}")
    match = re.search(r"project\(birch\s+VERSION\s+([0-9]+(?:\.[0-9]+){2,3})\s", (ROOT / "CMakeLists.txt").read_text())
    if not match:
        raise RuntimeError("Cannot read Birch version")
    cmake, ctest = tool("cmake"), tool("ctest")
    if not args.skip_build:
        for command in build_commands(cmake, args.preset, "legacy", testing=True):
            run(command)
    cache = cache_values(build)
    if cache.get("BIRCH_SCOPE") != "legacy" or cache.get("BUILD_TESTING") != "ON":
        raise RuntimeError("Demo packaging needs a tested legacy tree. Rerun without --skip-build.")
    executable(build, "Release")
    build_info = build_manifest(build, "Release")
    if build_info["platform"] != system:
        raise RuntimeError("Packaging performs native run checks; use the target OS, not a cross-compiled binary")
    if (not cache.get("CMAKE_CONFIGURATION_TYPES") and cache.get("CMAKE_BUILD_TYPE") != "Release") or cache.get("BIRCH_SANITIZE") == "ON":
        raise RuntimeError("Distribution requires a non-sanitized Release configuration")
    target = platform_key(system, build_info["processor"])
    if system == "Windows" and (target != "windows-x86_64" or build_info.get("compilerId") != "MSVC" or build_info.get("msvcRuntime") != "MultiThreaded"):
        raise RuntimeError("Windows distribution requires MSVC x64 with the static Release runtime; use --preset windows-release")
    name = f"birch-{match[1]}-{target}"
    OUTPUT.mkdir(parents=True, exist_ok=True)
    final = OUTPUT / name
    archive = OUTPUT / (name + (".zip" if system == "Windows" else ".tar.gz"))
    if final.exists() or archive.exists():
        if not args.replace:
            raise RuntimeError("Package already exists; use --replace to regenerate this output")
        if not final.is_dir() or not (final / MARKER).is_file() or final.is_symlink():
            raise RuntimeError("Refusing to replace output without a Birch generated-package marker")
    run([ctest, "--test-dir", str(build), "-C", "Release", "--output-on-failure", "--no-tests=error"])
    lock = json.loads((ROOT / "third_party/dependencies.lock.json").read_text())
    epoch = int(os.environ.get("SOURCE_DATE_EPOCH", str(int(datetime.now(timezone.utc).timestamp()))))
    if not 0 <= epoch <= 4294967295:
        raise RuntimeError("SOURCE_DATE_EPOCH must be in 0..4294967295")
    with tempfile.TemporaryDirectory(prefix=".stage-", dir=OUTPUT) as temporary:
        package = Path(temporary) / name
        run([cmake, "--build", str(build), "--config", "Release", "--target", "birch_world_packs",
             "--parallel", "1" if system == "Windows" else "2"])
        run([cmake, "--install", str(build), "--config", "Release", "--prefix", str(package)])
        binary_name = "fabric.exe" if system == "Windows" else "fabric"
        for required in (binary_name, "games/fabric/game.yaml", "games/fabric/scripts/game.lua", "engine/shaders/scene.vert.spv", "engine/shaders/scene.frag.spv", "engine/shaders/scene_world_lighting.frag.spv", "engine/shaders/scene.metal",
                         "engine/shaders/scene_shadow.frag.spv", "engine/shaders/graphics.vert.spv",
                         "engine/shaders/graphics.frag.spv", "engine/shaders/graphics_depth.frag.spv",
                         "engine/shaders/graphics_filter_depth.frag.spv"):
            if not (package / required).is_file():
                raise RuntimeError(f"Install incomplete: {required}")
        for world_name in ("peaceful", "mini", "xtreme", "mountain-vista", "laboratory", "hazardous",
                           "hazardous-medium", "hazardous-light", "dangerous", "gullrock-light", "rainwatch-bend"):
            if not (package / "world-packs" / f"{world_name}.birchpack").is_file():
                raise RuntimeError(f"Install incomplete: missing packed world {world_name}")
        for tile in ("dirt.png", "bark.png", "stone.png", "grotto.png", "deck.png"):
            if not (package / "games/birch_demo/textures" / tile).is_file():
                raise RuntimeError(f"Install incomplete: missing voxel texture {tile}")
        if (package / "birch-development-root.txt").exists():
            raise RuntimeError("Development-only asset pointer must not be installed")
        stage_public_docs(package)
        shutil.copy2(ROOT / "third_party/dependencies.lock.json", package / "third_party/dependencies.lock.json")
        shutil.copy2(ROOT / "third_party/README.md", package / "third_party/README.md")
        write_launcher(package, system)
        (package / MARKER).write_text("Generated by scripts/package.py; local output only.\n")
        (package / "SOURCE-MANIFEST.json").write_text(json.dumps(source_manifest(), indent=2, sort_keys=True) + "\n")
        verify_package(package, system, match[1])
        symbols = capture(["readelf", "--version-info", "--wide", str(package / binary_name)], optional=True) if system == "Linux" else "not applicable"
        library_command = {"Linux": ["ldd"], "Darwin": ["otool", "-L"], "Windows": ["dumpbin", "/dependents"]}[system]
        runtime_notes = {
            "Linux": "Compatible system C/C++ libraries, Vulkan loader/driver and display are required. Optional development sysroot is not included.",
            "Windows": "64-bit Windows with an up-to-date Vulkan-capable graphics driver is required for graphical play. MSVC static runtime; no separate VC redistributable needed. This is an unsigned development package.",
            "Darwin": f"macOS deployment target {build_info.get('osxDeploymentTarget') or 'unspecified'} with Metal-capable hardware. Native Metal shaders compile at launch; no Vulkan SDK required. This is an unsigned, unnotarized development package; Gatekeeper may require user approval."
        }
        metadata = {
            "engine_version": match[1], "game_api_version": 1, "content_schema_version": 1,
            "target": target, "package_timestamp_utc": datetime.fromtimestamp(epoch, timezone.utc).isoformat(),
            "source_date_epoch": epoch, "host": platform.platform(), "machine": platform.machine(),
            "build": {key: build_info[key] for key in ("platform", "processor", "compilerId", "compilerVersion", "configuration", "msvcRuntime", "osxDeploymentTarget") if key in build_info},
            "build_type": "Release", "cmake": capture([cmake, "--version"]),
            "compiler_flags": {k: v for k, v in cache.items() if k in ("CMAKE_CXX_FLAGS", "CMAKE_CXX_FLAGS_RELEASE", "CMAKE_C_FLAGS", "CMAKE_C_FLAGS_RELEASE", "CMAKE_EXE_LINKER_FLAGS", "BIRCH_SANITIZE")},
            "dependency_lock_sha256": digest(ROOT / "third_party/dependencies.lock.json"),
            "dependencies": lock["sources"], "pinned_build_tools": lock["python_tools"],
            "git_commit": capture(["git", "rev-parse", "HEAD"], optional=True),
            "git_tracked_source_modified": source_is_modified(),
            "source_manifest_sha256": digest(package / "SOURCE-MANIFEST.json"),
            "binary_sha256": digest(package / binary_name),
            "world_binary_sha256": digest(package / ("world_playtest.exe" if system == "Windows" else "world_playtest")),
            "dynamic_library_report": capture([*library_command, str(package / binary_name)], optional=True),
            "required_symbol_versions": sorted(set(re.findall(r"(?:GLIBCXX|GLIBC|CXXABI)_[0-9.]+", symbols))),
            "verification": {"ctest": "passed during packaging", "relocated_validation": "passed", "relocated_headless": "passed", "relocated_world_version_and_assets": "passed", "clean_second_machine": "not verified", "native_gpu": "not tested by packaging", "human_course_playtest": "not certified by packaging"},
            "runtime_note": runtime_notes[system],
        }
        (package / "BUILD-METADATA.json").write_text(json.dumps(metadata, indent=2, sort_keys=True) + "\n")
        manifest = "".join(f"{digest(p)}  {p.relative_to(package).as_posix()}\n" for p in sorted(package.rglob("*")) if p.is_file())
        (package / "SHA256SUMS").write_text(manifest)
        staged_archive = Path(temporary) / archive.name
        archive_package(package, staged_archive, epoch)
        unpack_and_verify(staged_archive, name, system, match[1])
        if final.exists():
            shutil.rmtree(final)
        package.rename(final)
        staged_archive.replace(archive)
    (OUTPUT / (archive.name + ".sha256")).write_text(f"{digest(archive)}  {archive.name}\n", encoding="ascii", newline="\n")
    print(f"Local package: {final}\nArchive: {archive}\nNo files were uploaded or published.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"package: {exc}", file=sys.stderr)
        sys.exit(1)
