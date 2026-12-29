#!/usr/bin/env python3
"""Build a desktop component and its runtime dependencies without running tests."""
import argparse
import platform
import subprocess
import sys

from devtools import PRESETS, SCOPES, build_commands, default_preset, run, tool, verify_selection


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scope", choices=SCOPES, default="engine")
    parser.add_argument("--preset", choices=PRESETS, default=default_preset())
    args = parser.parse_args()
    if args.scope == "bt" and platform.system() != "Windows":
        parser.error("The BT desktop client requires Windows. For Linux use the dedicated server build.")
    for command in build_commands(tool("cmake"), args.preset, args.scope, testing=False):
        run(command)
    verify_selection(args.preset, args.scope, testing=False)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(f"build: {exc}")
