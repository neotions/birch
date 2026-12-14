#!/usr/bin/env python3
"""Start the extracted Linux campaign through its Go entry point on loopback."""

import argparse
import os
import pathlib
import re
import signal
import socket
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=pathlib.Path)
    root = parser.parse_args().install.resolve()
    accounts = root / "dangerous_cavern_accounts"
    version = subprocess.check_output([accounts, "--version"], text=True).strip()
    if version != "0.4.8.1":
        raise SystemExit("Wrong account-service version.")
    with tempfile.TemporaryDirectory(prefix="cavern-run-") as work:
        work = pathlib.Path(work)
        state = work / "account-state"
        config = root / "multiplayer.json"
        if config.exists():
            raise SystemExit("Run the smoke test on a disposable extracted candidate.")
        with socket.socket(socket.AF_INET) as reserve:
            reserve.bind(("127.0.0.1", 0))
            port = reserve.getsockname()[1]
        address = f"127.0.0.1:{port}"
        flags = ["--profile-dir", state, "--config", config]
        environment = {**os.environ, "HOME": str(work), "DISPLAY": "", "WAYLAND_DISPLAY": ""}
        subprocess.run([accounts, "setup", *flags, "--address", address],
                       cwd=work, env=environment, check=True, timeout=15)
        try:
            for index in range(2):
                args = [accounts, "server", *flags]
                with (work / f"host-{index}.log").open("w+") as host_log:
                    server = subprocess.Popen(args, cwd=work, env=environment,
                                              stdout=host_log, stderr=host_log)
                    try:
                        deadline = time.monotonic() + 55
                        while time.monotonic() < deadline and server.poll() is None:
                            status = subprocess.check_output([accounts, "status", version],
                                                             cwd=work, env=environment, text=True, timeout=8)
                            if status.strip() == f"ONLINE {address} 0 5":
                                break
                            time.sleep(0.1)
                        else:
                            host_log.seek(0)
                            raise RuntimeError(host_log.read()[-3000:])
                        duplicate = subprocess.run(
                            [accounts, "host", "--port", "0", "--profile-dir", state],
                            cwd=work, env=environment, capture_output=True, text=True, timeout=10,
                        )
                        if duplicate.returncode == 0 or not re.search(r"owns|exclusively lock", duplicate.stderr):
                            raise RuntimeError("A concurrent writer was not refused.")
                        server.send_signal(signal.SIGTERM)
                        if server.wait(timeout=12) != 0:
                            host_log.seek(0)
                            raise RuntimeError(host_log.read()[-3000:])
                    finally:
                        if server.poll() is None:
                            server.kill()
                            server.wait(timeout=5)
                    print(f"Pass {index + 1}: READY, correct TLS status, exclusive profile lock and SIGTERM drain")
        finally:
            config.unlink()


if __name__ == "__main__":
    main()
