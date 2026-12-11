"""Exercise the normal client's bootstrap in two console-only processes."""

import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading
import time


class Probe:
    def __init__(self, executable, *args):
        self.lines = queue.Queue()
        self.events = []
        self.process = subprocess.Popen(
            [str(executable), "--verify-coop-bootstrap", *map(str, args)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace",
            creationflags=subprocess.CREATE_NO_WINDOW,
            env={**os.environ, "SDL_VIDEO_DRIVER": "disabled-for-headless-bootstrap"},
        )
        threading.Thread(target=self.read_lines, daemon=True).start()

    def read_lines(self):
        for line in self.process.stdout:
            self.lines.put(line.rstrip())
        self.lines.put(None)

    def expect(self, prefix, seconds):
        deadline = time.monotonic() + seconds
        while (remaining := deadline - time.monotonic()) > 0:
            try:
                line = self.lines.get(timeout=remaining)
            except queue.Empty:
                break
            if line is None:
                break
            if not line.startswith("BOOTSTRAP_INVITE "):
                self.events.append(line)
            if line.startswith(prefix):
                return line
        raise AssertionError(f"Missing {prefix} from PID {self.process.pid}. Output: {self.events}")

    def acknowledge(self):
        if self.process.poll() is None:
            try:
                self.process.stdin.write("q")
                self.process.stdin.flush()
            except OSError:
                pass

    def close(self):
        self.acknowledge()
        try:
            self.process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=3)


class OwnedHostProcess:
    """Keep the exact process handle so failed assertions can still clean up."""

    def __init__(self, pid, expected):
        kernel = self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.DWORD)
        kernel.OpenProcess.restype = wintypes.HANDLE
        kernel.QueryFullProcessImageNameW.argtypes = (
            wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD),
        )
        kernel.WaitForSingleObject.argtypes = (wintypes.HANDLE, wintypes.DWORD)
        kernel.TerminateProcess.argtypes = (wintypes.HANDLE, wintypes.UINT)
        kernel.CloseHandle.argtypes = (wintypes.HANDLE,)
        access = 0x100000 | 0x1000 | 0x0001  # synchronize, query image name, terminate
        self.handle = kernel.OpenProcess(access, False, pid)
        if not self.handle:
            raise ctypes.WinError(ctypes.get_last_error())
        actual = ctypes.create_unicode_buffer(32768)
        length = wintypes.DWORD(len(actual))
        if not kernel.QueryFullProcessImageNameW(self.handle, 0, actual, ctypes.byref(length)) or (
            Path(actual.value).resolve() != expected.resolve()
        ):
            kernel.CloseHandle(self.handle)
            raise AssertionError(f"Unexpected dedicated process image for PID {pid}: {actual.value}")

    def close(self):
        if self.kernel.WaitForSingleObject(self.handle, 250) == 0x102:
            self.kernel.TerminateProcess(self.handle, 1)
            self.kernel.WaitForSingleObject(self.handle, 2000)
        self.kernel.CloseHandle(self.handle)


def fields(line):
    return dict(part.split("=", 1) for part in line.split() if "=" in part)


def main():
    game = Path(sys.argv[1]).resolve()
    host = guest = dedicated = None
    sentinel = {"character.sqlite3": b"not a character database", "discipline.sqlite3": b"not a discipline database"}
    with tempfile.TemporaryDirectory(prefix="cavern-coop-probe-", dir=Path.cwd()) as scratch:
        profiles = [Path(scratch) / name for name in ("host-profile", "guest-profile")]
        for profile in profiles:
            profile.mkdir()
            for name, data in sentinel.items():
                (profile / name).write_bytes(data)
        try:
            host = Probe(game, "host", profiles[0])
            child = fields(host.expect("BOOTSTRAP_CHILD ", 12))
            dedicated = OwnedHostProcess(int(child["pid"]), game.with_name("dangerous_cavern_host.exe"))
            host_ready = host.expect("BOOTSTRAP_HOST ", 70)
            host_state = fields(host_ready)
            assert int(host_state["pid"]) == host.process.pid
            assert host_state["dedicated"] == child["pid"]
            invite = host.expect("BOOTSTRAP_INVITE ", 5).split(" ", 1)[1]
            guest = Probe(game, "join", profiles[1], invite)
            guest_ready = guest.expect("BOOTSTRAP_JOIN ", 22)
            guest_state = fields(guest_ready)
            assert int(guest_state["pid"]) == guest.process.pid != host.process.pid
            assert guest_state["peer"] == host_state["actor"] != guest_state["actor"]
            assert host_state["item"] == "danger_sword" and guest_state["item"] == "danger_wand"
            assert host_state["profile"] == guest_state["profile"] == "isolated"
            departed = host.expect("BOOTSTRAP_HOST_LEFT ", 12)
            resumed = guest.expect("BOOTSTRAP_RESUME ", 18)
            resume_state = fields(resumed)
            assert fields(departed)["dedicated_still_running"] == "1"
            assert fields(departed)["peer"] == resume_state["actor"] == guest_state["actor"]
            assert int(resume_state["generation"]) > int(resume_state["original_generation"])
            assert resume_state["inventory_preserved"] == "1"
            assert guest.process.wait(timeout=5) == 0
            host.acknowledge()
            assert host.process.wait(timeout=5) == 0
            for profile in profiles:
                assert {path.name: path.read_bytes() for path in profile.iterdir()} == sentinel
            print(host_ready)
            print(guest_ready)
            print(departed)
            print(resumed)
        finally:
            if guest is not None:
                guest.close()
            if host is not None:
                host.close()
            if dedicated is not None:
                dedicated.close()


if __name__ == "__main__":
    main()
