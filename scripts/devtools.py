"""Shared, shell-free developer tooling for Windows, macOS and Linux."""
from __future__ import annotations

import json
import os
from pathlib import Path
import platform
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent
PRESETS = ("release", "debug", "sanitize", "windows-release", "windows-debug")


def platform_key(system: str | None = None, machine: str | None = None) -> str:
    system = system or platform.system()
    machine = (machine or platform.machine()).lower()
    arch = {"amd64": "x86_64", "x64": "x86_64", "aarch64": "arm64"}.get(machine, machine)
    return f"{ {'Darwin': 'macos', 'Windows': 'windows', 'Linux': 'linux'}.get(system, system.lower())}-{arch}"


def default_preset(system: str | None = None) -> str:
    return "windows-release" if (system or platform.system()) == "Windows" else "release"


def configuration(preset: str) -> str:
    return "Debug" if preset in ("debug", "sanitize", "windows-debug") else "Release"


def tool_dirs(root: Path = ROOT) -> list[Path]:
    # Invoke the wheel's native programs directly, not pip's Python entry-point
    # wrappers. This needs neither PYTHONPATH nor privilege-dependent symlinks.
    return [root / ".tools/python/cmake/data/bin", root / ".tools/python/clang_format/data/bin",
            root / ".tools/python/ninja/data/bin", root / ".tools/python/bin",
            root / ".tools/python/Scripts", root / ".tools/bin"]


def tool(name: str, root: Path = ROOT, system: str | None = None) -> str:
    suffix = ".exe" if (system or platform.system()) == "Windows" else ""
    for directory in tool_dirs(root):
        local = directory / (name + suffix)
        if local.is_file():
            return str(local)
    found = shutil.which(name)
    if not found:
        raise RuntimeError(f"Missing {name}. Run Python scripts/bootstrap.py first.")
    return found


def native_environment(*, software: bool = False, offscreen: bool = False,
                       root: Path = ROOT, system: str | None = None,
                       base: dict[str, str] | None = None) -> dict[str, str]:
    system = system or platform.system()
    env = (os.environ if base is None else base).copy()
    directories = [str(p) for p in tool_dirs(root) if p.is_dir()]
    if system == "Linux":
        prefix = root / ".tools/sysroot/usr"
        if (prefix / "bin").is_dir():
            directories.append(str(prefix / "bin"))
        libs = prefix / "lib/x86_64-linux-gnu"
        if libs.is_dir():
            env["LD_LIBRARY_PATH"] = str(libs) + (os.pathsep + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        env.setdefault("MESA_SHADER_CACHE_DIR", str(root / ".deps/mesa-cache"))
        if software:
            driver = prefix / "share/vulkan/icd.d/lvp_icd.json"
            if not driver.is_file():
                raise RuntimeError("--software needs the optional Linux prefix: Python scripts/bootstrap.py --linux-tools")
            env["VK_DRIVER_FILES"] = str(driver)
        if offscreen:
            env["SDL_VIDEODRIVER"] = "offscreen"
    elif software or offscreen:
        raise RuntimeError("--software and --offscreen are Linux-only; native Windows/macOS GPU smoke uses a display")
    env["PATH"] = os.pathsep.join([*directories, env.get("PATH", "")])
    return env


def run(command: list[str], *, cwd: Path = ROOT, software: bool = False,
        offscreen: bool = False) -> None:
    # Always use an argument vector. Spaces in source/build/install directories
    # must not turn into shell syntax, on either Windows or POSIX.
    command = [str(item) for item in command]
    env = native_environment(software=software, offscreen=offscreen)
    # Windows CreateProcess does not use env["PATH"] to locate command[0].
    # Resolve bare commands ourselves, including the local CMake/Ninja wheels.
    if not os.path.dirname(command[0]):
        found = shutil.which(command[0], path=env["PATH"])
        if not found:
            raise RuntimeError(f"Command not found in the native tool environment: {command[0]}")
        command[0] = str(Path(found).resolve())
    print("+ " + subprocess.list2cmdline(command), flush=True)
    subprocess.run(command, cwd=cwd, env=env, check=True)


def build_manifest(build: Path, config: str) -> dict:
    path = build / f"birch-build-{config}.json"
    if not path.is_file():
        raise RuntimeError(f"Build metadata missing: {path}. Configure/build the selected preset first.")
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("schemaVersion") != 1 or data.get("configuration") != config:
        raise RuntimeError(f"Unsupported or mismatched build metadata: {path}")
    if Path(data["binaryDir"]).resolve() != build.resolve():
        raise RuntimeError("Build tree was relocated; reconfigure it before running tools")
    return data


def executable(build: Path, config: str, *, world: bool = False) -> Path:
    manifest = build_manifest(build, config)
    key = "worldExecutable" if world else "executable"
    if key not in manifest:
        raise RuntimeError("World build metadata missing. Run scripts/build.py --scope legacy first.")
    binary = Path(manifest[key])
    if not binary.is_file():
        raise RuntimeError(f"Binary missing: {binary}. Build the selected configuration first.")
    return binary


def cache_values(build: Path) -> dict[str, str]:
    result = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith(("//", "#")) or ":" not in line or "=" not in line:
            continue
        key, value = line.split("=", 1)
        result[key.split(":", 1)[0]] = value
    return result


SCOPES = ("engine", "bt", "dc", "active", "legacy")


def build_commands(cmake: str, preset: str, scope: str, *, testing: bool,
                   gpu: bool = False) -> tuple[list[str], list[str]]:
    """Always reset sticky CMake options when reusing a preset directory."""
    configure = [cmake, "--preset", preset, f"-DBIRCH_SCOPE={scope}",
                 f"-DBUILD_TESTING={'ON' if testing else 'OFF'}",
                 f"-DBIRCH_GPU_TESTS={'ON' if gpu else 'OFF'}", "-DBIRCH_DEDICATED_SERVER=OFF"]
    # Multiple Visual Studio projects can race while regenerating the same tree.
    jobs = ["--parallel", "1"] if preset.startswith("windows-") else []
    target = "birch_checks" if testing else "birch_build"
    return configure, [cmake, "--build", "--preset", preset, *jobs, "--target", target]


def verify_selection(preset: str, scope: str, *, testing: bool, gpu: bool = False) -> None:
    """Stop before CTest if a concurrent configure switched the preset."""
    cache = cache_values(ROOT / "build" / preset)
    expected = {"BIRCH_SCOPE": scope, "BUILD_TESTING": "ON" if testing else "OFF",
                "BIRCH_GPU_TESTS": "ON" if gpu else "OFF"}
    if any(cache.get(key) != value for key, value in expected.items()):
        raise RuntimeError(f"{preset} selection changed during the build. Run one scope at a time.")
