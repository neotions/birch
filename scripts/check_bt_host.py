"""Quick GCC conversion check for the Bit Titans host and its included headers."""
import argparse
import io
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
HOST = "games/bittitan/host_main.cpp"


def check(root, compiler):
    cmake = (root / "games/bittitan/CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r'set\(BITTITAN_VERSION "([\d.]+)"\)', cmake)
    if not version:
        raise SystemExit("Could not read BITTITAN_VERSION")
    return subprocess.run([
        compiler, "-std=c++20", "-fsyntax-only", "-Werror=conversion", "-DNDEBUG",
        "-DNOMINMAX", "-DWIN32_LEAN_AND_MEAN", f'-DBITTITAN_VERSION="{version[1]}"',
        "-Iengine/include", "-I.", HOST,
    ], cwd=root).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("revision", nargs="?", help="Git commit to check, defaults to local files")
    args = parser.parse_args()
    portable = ROOT / ".tools/w64devkit/bin/g++.exe"
    compiler = str(portable) if portable.is_file() else shutil.which("g++")
    if not compiler:
        parser.error("Need g++ on PATH or .tools/w64devkit/bin/g++.exe")
    if not args.revision:
        return check(ROOT, compiler)

    # Check just the outgoing snapshot even when other edits share the same headers.
    sha = subprocess.check_output(
        ["git", "rev-parse", "--verify", "--end-of-options", args.revision + "^{commit}"],
        cwd=ROOT, text=True).strip()
    source = subprocess.check_output([
        "git", "archive", "--format=zip", sha, "--", HOST, "games/bittitan/CMakeLists.txt",
        "games/bittitan/*.hpp", "games/bittitan/*.inc", "games/shared/identity/*.hpp",
        "engine/include",
    ], cwd=ROOT)
    with tempfile.TemporaryDirectory() as folder:
        with zipfile.ZipFile(io.BytesIO(source)) as archive:
            archive.extractall(folder)
        return check(Path(folder), compiler)


if __name__ == "__main__":
    raise SystemExit(main())
