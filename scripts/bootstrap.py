#!/usr/bin/env python3
"""Bootstrap pinned Birch sources/tools without changing the host system.

Default: verified source archives plus CMake, Ninja and clang-format for this OS. --linux-tools adds the
optional Debian 13 amd64 SDL/X11 headers, glslang, Lavapipe, and Xvfb prefix.
Use --offline to require already cached archives, wheels, and .deb packages.
"""
from __future__ import annotations
import argparse
import concurrent.futures
import hashlib
import json
import os
import pathlib
import platform
import subprocess
import sys
import urllib.request

from devtools import platform_key, tool, native_environment

ROOT = pathlib.Path(__file__).resolve().parent.parent
# The lockfile lists each dependency's download URL, filename and expected SHA-256.
LOCK = json.loads((ROOT / 'third_party/dependencies.lock.json').read_text())


def digest(path: pathlib.Path) -> str:
    # Read 1 MiB at a time so even large archives fit in a small memory budget.
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def acquire(url: str, path: pathlib.Path, expected: str, offline: bool) -> pathlib.Path:
    # Verify cached files on every run, including offline runs. Leave a bad
    # file in place so the developer can inspect it before retrying.
    if path.exists():
        if digest(path) != expected:
            raise RuntimeError(f'Checksum mismatch: {path}; remove this file and retry')
        return path
    if offline:
        raise RuntimeError(f'Offline cache missing: {path}')
    path.parent.mkdir(parents=True, exist_ok=True)
    # Only give the download its final name after it passes verification.
    # An interrupted download can never be mistaken for a complete archive.
    temporary = path.with_name(path.name + '.download')
    print(f'Downloading {path.name}', flush=True)
    try:
        with urllib.request.urlopen(url, timeout=120) as incoming, temporary.open('wb') as outgoing:
            while chunk := incoming.read(1024 * 1024):
                outgoing.write(chunk)
        if digest(temporary) != expected:
            raise RuntimeError(f'Upstream checksum mismatch: {url}')
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)
    return path


def link(name: str, relative_target: str) -> None:
    # Linux only. Relative links keep working if the checkout moves.
    dest = ROOT / '.tools/bin' / name
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.unlink(missing_ok=True)
    dest.symlink_to(relative_target)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--offline', action='store_true')
    parser.add_argument('--linux-tools', action='store_true', help='Extract pinned Debian 13 amd64 development and software-rendering packages locally')
    parser.add_argument('--skip-python-tools', action='store_true', help='Skip all local Python tool wheels; use host CMake >=3.25, Ninja and clang-format 20.1.8')
    args = parser.parse_args()

    # 1. Cache the source archives CMake needs on every platform. Downloads
    # run in parallel. Calling result() surfaces any errors before we continue.
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
        work = [pool.submit(acquire, dep['url'], ROOT / 'third_party/archives' / dep['archive'], dep['sha256'], args.offline) for dep in LOCK['sources'].values()]
        for done in work:
            done.result()

    # 2. Pick the tool packages (Python wheels) for this OS and CPU.
    # Skip this step when the developer already has the required tools.
    if not args.skip_python_tools:
        key = platform_key()
        if key not in LOCK['tool_wheels']:
            raise RuntimeError(f'No pinned tool wheels for {key}. Install native CMake >=3.25, Ninja and clang-format 20.1.8, then use --skip-python-tools.')
        wheels = LOCK['tool_wheels'][key]
        wheel_dir = ROOT / '.tools/wheels'
        with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
            work = [pool.submit(acquire, dep['url'], wheel_dir / dep['file'], dep['sha256'], args.offline) for dep in wheels]
            archives = [done.result() for done in work]
        # Install only the verified wheels into this checkout. With --no-index
        # and --no-deps, pip won't look online for additional packages.
        subprocess.run([sys.executable, '-m', 'pip', 'install', '--no-index', '--no-deps', '--upgrade', '--target', str(ROOT / '.tools/python'), *map(str, archives)], check=True)
        # No symlink creation or PATH edits are required. Use native binaries
        # inside the wheel; pip's generated Python wrappers need PYTHONPATH.
        for name in ('cmake', 'ctest', 'ninja', 'clang-format'):
            subprocess.run([tool(name), '--version'], env=native_environment(), check=True)

    # 3. Optional Linux setup. Unpack Debian tools and libraries into a local
    # directory tree (sysroot) without installing system-wide packages.
    if args.linux_tools:
        if platform.system() != 'Linux' or platform.machine() not in ('x86_64', 'AMD64'):
            raise RuntimeError('--linux-tools only supports Debian 13-compatible Linux x86_64')
        deps = LOCK['linux_amd64_packages']
        with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
            work = [pool.submit(acquire, dep['url'], ROOT / '.tools/debs' / dep['file'], dep['sha256'], args.offline) for dep in deps]
            archives = [done.result() for done in work]
        # Serial extraction prevents shared directory/symlink creation races.
        for archive in archives:
            subprocess.run(['dpkg-deb', '-x', str(archive), str(ROOT / '.tools/sysroot')], check=True)
        for name in ('glslangValidator', 'spirv-val', 'spirv-dis', 'Xvfb', 'xauth'):
            link(name, f'../sysroot/usr/bin/{name}')
    print('Birch dependencies verified. Next: Python scripts/check.py (use your Python command).')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f'bootstrap: {exc}', file=sys.stderr)
        sys.exit(1)
