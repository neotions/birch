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

from devtools import (ROOT, PRESETS, SCOPES, build_commands, configuration,
                      default_preset, run, tool, verify_selection)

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
    parser.add_argument("--scope", choices=SCOPES, default="engine",
                        help="Build and test this desktop component only (default: engine)")
    parser.add_argument("--preset", choices=PRESETS, default=default_preset())
    parser.add_argument("--format-only", action="store_true", help="Only check C/C++ formatting and Python syntax")
    parser.add_argument("--fix-format", action="store_true", help="Rewrite owned C/C++ source formatting before checking")
    parser.add_argument("--skip-format", action="store_true", help="Compatibility option. Formatting is already separate from scoped checks.")
    parser.add_argument("--gpu", action="store_true", help="Include the selected component’s graphics tests")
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
    if args.gpu and args.scope == "bt" and platform.system() != "Windows":
        parser.error("BT graphics tests require Windows")
    if args.format_only or args.fix_format:
        for path in sorted([*(ROOT / "scripts").glob("*.py"), *(ROOT / "tests").glob("*.py")]):
            ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
        format_sources(args.fix_format)
    if args.format_only:
        print("PASS: formatting and Python syntax")
        return 0

    # One canonical tree per preset. Always reset scope and graphics so a prior
    # package, GPU run or BUILD_TESTING=OFF cannot silently change this check.
    cmake, ctest = tool("cmake"), tool("ctest")
    for command in build_commands(cmake, args.preset, args.scope, testing=True, gpu=args.gpu):
        run(command)
    verify_selection(args.preset, args.scope, testing=True, gpu=args.gpu)
    run([ctest, "--test-dir", str(ROOT / "build" / args.preset),
         "-C", configuration(args.preset), "--output-on-failure", "--no-tests=error"],
        software=args.software, offscreen=args.gpu and platform.system() == "Linux")
    print(f"PASS: {args.scope} ({args.preset}, GPU checks {'on' if args.gpu else 'off'})")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, SyntaxError, subprocess.CalledProcessError) as exc:
        print(f"check: {exc}", file=sys.stderr)
        sys.exit(1)
