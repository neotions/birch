"""Launch the supervisor with redirected streams and isolated report storage."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(exe, root, *args):
    return subprocess.run([exe, "--diagnostic-run", *args], cwd=root,
                          env=dict(os.environ, LOCALAPPDATA=root),
                          capture_output=True, timeout=40)


with tempfile.TemporaryDirectory() as root:
    fixture, *apps = sys.argv[1:]
    assert apps and len(apps) % 2 == 0
    directory = Path(root) / "Birch" / "Diagnostics"
    for product, exe in zip(apps[::2], apps[1::2]):
        pending = directory / product / "pending.txt"
        assert run(exe, root, "--version").returncode == 0 and not pending.exists()
        assert run(exe, root, "--unknown-private-argument").returncode == 1
        text = pending.read_text()
        assert "exit=1\n" in text and "exception" in text and "private" not in text
    pending = directory / "test" / "pending.txt"
    assert run(fixture, root, "normal").returncode == 0 and not pending.exists()
    assert run(fixture, root, "handled").returncode == 1
    text = pending.read_text()
    assert len(text) <= 1024 and "private" not in text
    assert text.endswith("interact,gpu-error\n") and text.count("tick") == 8
    assert run(fixture, root, "native").returncode == 0xe0110022
    text = pending.read_text()
    assert "exception=e0110022\n" in text and "focus=station\n" in text
    assert run(fixture, root, "normal").returncode == 0
    assert pending.read_text() == text
