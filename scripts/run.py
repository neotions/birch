#!/usr/bin/env python3
"""Run Fabric or the native World playtest from any working directory."""
from __future__ import annotations
import argparse
from pathlib import Path
import subprocess
import sys
from devtools import ROOT, PRESETS, configuration, default_preset, executable, run


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preset", choices=PRESETS, default=default_preset())
    parser.add_argument("--build-dir", type=Path, help="Explicit configured CMake build tree")
    parser.add_argument("--config", choices=("Release", "Debug", "RelWithDebInfo", "MinSizeRel"))
    parser.add_argument("--world", action="store_true", help="Run the native World playtest")
    parser.add_argument("--software", action="store_true", help="Use the optional Linux software Vulkan prefix")
    parser.add_argument("--offscreen", action="store_true", help="Linux-only SDL offscreen driver")
    args, remaining = parser.parse_known_args()
    if remaining and remaining[0] == "--":
        remaining.pop(0)
    build = args.build_dir.resolve() if args.build_dir else ROOT / "build" / args.preset
    binary = executable(build, args.config or configuration(args.preset), world=args.world)
    run([str(binary), *remaining], software=args.software, offscreen=args.offscreen)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"run: {exc}", file=sys.stderr)
        sys.exit(1)
