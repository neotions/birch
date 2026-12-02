#!/usr/bin/env python3
"""Run a command using optional local tools. No Bash dependency."""
import argparse
import subprocess
import sys
from devtools import run


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--software", action="store_true")
    parser.add_argument("--offscreen", action="store_true")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.command[:1] == ["--"]:
        args.command.pop(0)
    if not args.command:
        parser.error("provide a command after --")
    from pathlib import Path
    run(args.command, cwd=Path.cwd(), software=args.software, offscreen=args.offscreen)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"native_env: {exc}", file=sys.stderr)
        sys.exit(1)
