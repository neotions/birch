"""Exercise the shipping host and two real clients on loopback and explicit IPv4."""

import ctypes
from ctypes import wintypes
from http.client import HTTPConnection
import os
from pathlib import Path
import queue
import socket
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import parse_qs, urlencode, urlsplit


class Probe:
    def __init__(self, executable, *args, dedicated=False, environment=None):
        self.lines = queue.Queue()
        self.events = []
        self.process = subprocess.Popen(
            [str(executable), *([] if dedicated else ["--verify-coop-bootstrap"]), *map(str, args)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace",
            creationflags=subprocess.CREATE_NO_WINDOW,
            env={**(environment or os.environ), "SDL_VIDEO_DRIVER": "disabled-for-headless-bootstrap"},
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
            if not line.startswith(("BOOTSTRAP_INVITE ", "OPEN ", "READY ")) and "invite=" not in line:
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


def check_account_pipe(game):
    """The account launcher alone gets one response for each private request."""
    executable = game.with_name("dangerous_cavern_host.exe")
    command = [str(executable), "--account-pipe"]
    for args in (["--port", "0"], ["--bind", "127.0.0.1", "--advertise", "127.0.0.1"],
                 ["--allow", "127.0.0.1"], ["--account-pipe"]):
        result = subprocess.run([*command, *args], input=b"", capture_output=True,
                                timeout=10, creationflags=subprocess.CREATE_NO_WINDOW)
        assert result.returncode != 0 and not result.stdout

    invalid = [b"BAD", b"ISSUE -1 Ash", b"ISSUE 01 Ash", b"ISSUE 18446744073709551616 Ash",
               b"ISSUE 0 ", b"ISSUE 0 Two  Spaces", b"RESTORE 0 1 50 Guest", b"RESTORE 1 4 500 Class",
             b"RESTORE 1 2 nan Bad", b"RESTORE 1 2 -1 Bad", b"RESTORE 1 1 10000001 Bad", b"ISSUE 0 A\0B", b"ISSUE 0 " + b"X" * 400]
    account = b"987654321012345678"
    # Feed multiple frames and a line longer than a read buffer, then close
    # stdin. An unterminated request cannot mint a ticket at EOF.
    requests = b"\n".join(invalid) + b"\nISSUE " + account + b" Moon Brook\r\nISSUE 0 Stone_7\nISSUE 0 Unfinished"
    result = subprocess.run(command, input=requests, capture_output=True,
                            timeout=45, creationflags=subprocess.CREATE_NO_WINDOW)
    assert result.returncode == 0
    lines = result.stdout.split(b"\n")
    assert len(lines) == len(invalid) + 4 and lines[-1] == b""
    assert lines[0].startswith(b"READY ") and lines[0][6:].isdigit() and 0 < int(lines[0][6:]) <= 65535
    assert lines[1:-3] == [b"ERROR"] * len(invalid)
    assert account not in result.stdout and account not in result.stderr
    assert lines[-3] != lines[-2]
    for reply in lines[-3:-1]:
        assert reply.startswith(b"TICKET ") and 1 <= len(reply[7:]) <= 16
        assert all(c in b"0123456789abcdef" for c in reply[7:]) and int(reply[7:], 16) > 0
        assert reply[7:] not in result.stderr
    print("ACCOUNT_PIPE private_framing=ok guest=ok account=ok malformed=ok eof=ok")


def check_direct_host(game):
    """Exercise the dedicated CLI on loopback aliases without exposing the machine."""
    executable = game.with_name("dangerous_cavern_host.exe")
    for args in (["--bind", "127.0.0.2"], ["--advertise", "127.0.0.3"],
                 ["--bind", "0.0.0.0", "--advertise", "127.0.0.3"]):
        result = subprocess.run([str(executable), *args, "--ticks", "1"],
                                capture_output=True, timeout=10, creationflags=subprocess.CREATE_NO_WINDOW)
        assert result.returncode != 0 and b"invite=" not in result.stdout
    host = Probe(executable, "--bind", "127.0.0.2", "--advertise", "127.0.0.3",
                 "--allow", "127.0.0.1", "--port", "0", "--ticks", "360", dedicated=True)
    try:
        info = fields(host.expect("Dangerous Cavern campaign host listening=", 40))
        local = fields(host.expect("local_invite=", 2))["local_invite"]
        port = int(info["listening"].split(":")[1])
        assert info["listening"] == f"127.0.0.2:{port}" and port > 0
        assert info["invite"].startswith(f"birch-invite://v1/127.0.0.3:{port}/")
        assert local == info["invite"].replace("/127.0.0.3:", "/127.0.0.2:")
        # An unlisted source is closed immediately. The owner and allowed
        # friend are both held open for their normal initial handshake.
        for source in ("127.0.0.4", "127.0.0.1", "127.0.0.2"):
            with socket.create_connection(("127.0.0.2", port), timeout=2,
                                          source_address=(source, 0)) as peer:
                peer.settimeout(1.0 if source == "127.0.0.4" else .2)
                try:
                    closed = peer.recv(1) == b""
                except ConnectionResetError:
                    closed = True
                except TimeoutError:
                    closed = False
                assert closed == (source == "127.0.0.4"), f"Unexpected admission for {source}"
        assert host.process.wait(timeout=10) == 0
        print("DIRECT_HOST numeric_bind=ok advertised_invite=ok local_invite=ok source_filter=ok")
    finally:
        host.close()


def check_account_signin(game, scratch):
    """Use the installed service and helper. Decline locally, without contacting Discord."""
    program = game.with_name("dangerous_cavern_accounts.exe")
    app = "1581133885113114736"
    # Use the release helper with a disposable settings file and server key.
    # No live DNS, player profile, or production port is used.
    client = scratch / program.name
    shutil.copyfile(program, client)
    config = scratch / "multiplayer.json"
    env = {**os.environ, "APPDATA": str(scratch / "private")}
    with socket.socket() as reserve:
        reserve.bind(("127.0.0.1", 0))
        address = "127.0.0.1:" + str(reserve.getsockname()[1])
    common = dict(env=env, timeout=10, capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
    assert subprocess.run([client, "setup", "--address", address], **common).returncode == 0
    assert subprocess.run([client, "status"], **common).stdout.strip() == "OFFLINE " + address
    host = Probe(program, "server", "--config", config, dedicated=True, environment=env)
    helper = None
    try:
        host.expect("Dangerous Cavern multiplayer ready on TCP ", 40)
        assert subprocess.run([client, "status"], **common).stdout.strip() == "ONLINE " + address + " 0 5"
        version = subprocess.run([client, "--version"], **common).stdout.strip()
        assert version and version != "0.0.0.1"
        assert subprocess.run([client, "status", version], **common).stdout.strip() == "ONLINE " + address + " 0 5"
        assert subprocess.run([client, "status", "0.0.0.1"], **common).stdout.strip() == "HELPER " + version
        helper = Probe(client, "join", dedicated=True, environment=env)
        helper.process.stdin.write("guest server Brook Keeper\n")
        helper.process.stdin.flush()
        helper.expect("ERROR ", 8)
        assert helper.process.wait(timeout=3) != 0
        helper = Probe(client, "join", dedicated=True, environment=env)
        helper.process.stdin.write("discord@0.0.0.1 server Brook Keeper\n")
        helper.process.stdin.flush()
        helper.expect("ERROR Game and account helper versions differ.", 8)
        assert helper.process.wait(timeout=3) != 0
        helper = Probe(client, "join", dedicated=True, environment=env)
        helper.process.stdin.write(f"discord@{version} server Brook Keeper\n")
        helper.process.stdin.flush()
        url = urlsplit(helper.expect("OPEN ", 8)[5:])
        assert (url.scheme, url.netloc, url.path) == ("https", "discord.com", "/oauth2/authorize")
        query = parse_qs(url.query)
        assert query["scope"] == ["identify"] and query["client_id"] == [app]
        assert query["redirect_uri"] == ["http://127.0.0.1:51234/callback"]
        assert query["code_challenge_method"] == ["S256"] and len(query["code_challenge"][0]) == 43
        assert len(query["state"][0]) == 43 and "client_secret" not in query
        callback = HTTPConnection("127.0.0.1", 51234, timeout=4)
        try:
            denial = urlencode({"state": query["state"][0], "error": "access_denied"})
            callback.request("GET", "/callback?" + denial)
            response = callback.getresponse()
            assert response.status == 200 and b"cancelled" in response.read()
        finally:
            callback.close()
        helper.expect("ERROR Discord sign-in cancelled", 5)
        assert helper.process.wait(timeout=3) != 0 and host.process.poll() is None
        print("ACCOUNT_SIGNIN status=0/5 discord_only=ok guest_denied=ok pkce=ok loopback_cancel=ok")
    finally:
        if helper is not None:
            helper.close()
        if host.process.poll() is None:
            host.process.terminate()
        host.close()


def check_direct_clients(game, profiles, *, accounts=False):
    """Both shipping clients use Join Invite against a separate explicit host."""
    # An explicit same-address bind and advertisement is the LAN/VPN case.
    # The other probe checks different advertised and listening addresses.
    address = "127.0.0.2"
    common = ["--bind", address, "--advertise", address, "--allow", "127.0.0.1", "--port", "0"]
    if accounts:
        program = game.with_name("dangerous_cavern_accounts.exe")
        # The real account service can be running during a client-only update.
        private_dir = profiles[0].parent / "guest-server"
        host = Probe(program, "host", "--client-id=", "--profile-dir", private_dir, *common, dedicated=True)
        prefix, scheme = "Dangerous Cavern account host listening=", "dc-party://v1/"
    else:
        host = Probe(game.with_name("dangerous_cavern_host.exe"), *common,
                     "--ticks", "7200", dedicated=True)
        prefix, scheme = "Dangerous Cavern campaign host listening=", "birch-invite://v1/"
    owner = friend = None
    try:
        info = fields(host.expect(prefix, 40))
        local = fields(host.expect("local_invite=", 2))["local_invite"]
        assert info["listening"].startswith(address + ":")
        assert info["invite"] == local and local.startswith(scheme + address + ":")
        if accounts:
            assert local.endswith("/guest")
        owner = Probe(game, "join", profiles[0], local)
        friend = Probe(game, "join", profiles[1], info["invite"])
        first = fields(owner.expect("BOOTSTRAP_JOIN ", 24))
        second = fields(friend.expect("BOOTSTRAP_JOIN ", 24))
        assert int(first["pid"]) == owner.process.pid != friend.process.pid == int(second["pid"])
        assert first["peer"] == second["actor"] != first["actor"] == second["peer"]
        assert first["item"] == second["item"] == "danger_wand"
        assert first["area"] == second["area"] == "brook"
        assert first["profile"] == second["profile"] == "isolated"
        # Exercise abrupt client loss. The independent host must continue and
        # let the other real client move, reconnect and retain its actor.
        assert owner.process.poll() is None
        owner.process.terminate()
        owner.process.wait(timeout=5)
        resumed = fields(friend.expect("BOOTSTRAP_RESUME ", 18))
        assert resumed["actor"] == second["actor"] and resumed["inventory_preserved"] == "1"
        assert int(resumed["generation"]) > int(resumed["original_generation"])
        assert float(resumed["moved"]) >= .28
        assert friend.process.wait(timeout=5) == 0
        assert host.process.poll() is None
        print("ACCOUNT_PLAY" if accounts else "DIRECT_PLAY",
              "interface=127.0.0.2 clients=2 area=brook peer_loss=ok reconnect=ok inventory=ok")
    finally:
        if owner is not None:
            owner.close()
        if friend is not None:
            friend.close()
        if host.process.poll() is None:
            host.process.terminate()
        host.close()


def main():
    game = Path(sys.argv[1]).resolve()
    check_direct_host(game)
    check_account_pipe(game)
    host = guest = dedicated = None
    sentinel = {"character.sqlite3": b"not a character database", "discipline.sqlite3": b"not a discipline database"}
    with tempfile.TemporaryDirectory(prefix="cavern-coop-probe-", dir=Path.cwd()) as scratch:
        profiles = [Path(scratch) / name for name in ("host-profile", "guest-profile")]
        for profile in profiles:
            profile.mkdir()
            for name, data in sentinel.items():
                (profile / name).write_bytes(data)
        check_direct_clients(game, profiles)
        if game.with_name("dangerous_cavern_accounts.exe").is_file():
            check_account_signin(game, Path(scratch))
            check_direct_clients(game, profiles, accounts=True)
        for profile in profiles:
            assert {path.name: path.read_bytes() for path in profile.iterdir()} == sentinel
        if "--direct-only" in sys.argv[2:]:
            return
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
