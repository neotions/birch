#!/usr/bin/env python3
"""Run Birch's shared local/CI quality gates. Never installs or publishes anything."""
from __future__ import annotations

import argparse
import ast
import os
from pathlib import Path
import platform
import subprocess
import sys

from devtools import ROOT, PRESETS, tool, run, default_preset, configuration, executable, build_manifest
FORMAT_VERSION = "20.1.8"


def format_sources(fix: bool) -> None:
    local = ROOT / ".tools/clang_format/clang_format/data/bin" / ("clang-format.exe" if platform.system() == "Windows" else "clang-format")
    formatter = os.environ.get("CLANG_FORMAT")
    if not formatter:
        try:
            formatter = tool("clang-format")
        except RuntimeError:
            formatter = str(local) if local.is_file() else None
    if not formatter:
        raise RuntimeError(
            "Install the pinned formatter: Python scripts/bootstrap.py"
        )
    version = subprocess.check_output([formatter, "--version"], text=True).strip()
    if not version.endswith(" " + FORMAT_VERSION):
        raise RuntimeError(f"Expected clang-format {FORMAT_VERSION}; found {version}")
    files = sorted(
        str(p.relative_to(ROOT))
        for directory in ("engine", "app", "tests", "cmake/smoke")
        for p in (ROOT / directory).rglob("*")
        if p.suffix in (".cpp", ".hpp", ".h", ".c")
    )
    run([formatter, *( ["-i"] if fix else ["--dry-run", "--Werror"] ), *files])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preset", choices=PRESETS, default=default_preset())
    parser.add_argument("--format-only", action="store_true", help="Only check C/C++ formatting and Python syntax")
    parser.add_argument("--fix-format", action="store_true", help="Rewrite owned C/C++ source formatting before checking")
    parser.add_argument("--skip-format", action="store_true", help="Explicitly omit the C/C++ formatting gate")
    parser.add_argument("--gpu", action="store_true", help="Run GPU regression and three camera captures (Linux offscreen; Windows/macOS need a display)")
    parser.add_argument("--software", action="store_true", help="Use the rootless Lavapipe driver for --gpu")
    args = parser.parse_args()
    if args.skip_format and (args.format_only or args.fix_format):
        parser.error("--skip-format cannot be combined with --format-only or --fix-format")
    if args.software and not args.gpu:
        parser.error("--software requires --gpu")
    if args.format_only and args.gpu:
        parser.error("--format-only cannot be combined with --gpu")
    if args.software and platform.system() != "Linux":
        parser.error("--software is Linux-only")
    for path in sorted([*(ROOT / "scripts").glob("*.py"), *(ROOT / "tests").glob("*.py")]):
        ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
    run([sys.executable, str(ROOT / "tests/tooling_tests.py")])
    if not args.skip_format:
        format_sources(args.fix_format)
    if args.format_only:
        print("PASS: formatting and Python syntax")
        return 0
    cmake, ctest = tool("cmake"), tool("ctest")
    run([cmake, "--preset", args.preset])
    run([cmake, "--build", "--preset", args.preset])
    build = ROOT / "build" / args.preset
    config = configuration(args.preset)
    run([ctest, "--test-dir", str(build), "-C", config, "--output-on-failure", "--no-tests=error"])
    if args.gpu:
        artifacts = ROOT / "artifacts"
        artifacts.mkdir(exist_ok=True)
        metadata = build_manifest(build, config)
        render_tests = metadata.get("renderTests")
        if not render_tests or not Path(render_tests).is_file():
            raise RuntimeError("GPU regression binary missing; configure with BUILD_TESTING=ON")
        run([render_tests, str(ROOT / "engine/shaders"), str(artifacts / "renderer") ], software=args.software, offscreen=platform.system() == "Linux")
        for camera in (1, 2, 3):
            run([
                str(executable(build, config)), "--game", str(ROOT / "games/fabric"),
                "--smoke", "--frames", "3", "--camera", str(camera),
                "--capture", str(artifacts / f"smoke-camera-{camera}.bmp"),
            ], software=args.software, offscreen=platform.system() == "Linux")
    print("PASS: requested gates (GPU smoke does not certify movement feel or course completion)")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, SyntaxError, subprocess.CalledProcessError) as exc:
        print(f"check: {exc}", file=sys.stderr)
        sys.exit(1)
