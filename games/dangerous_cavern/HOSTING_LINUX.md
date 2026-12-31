# Dangerous Cavern dedicated host for Linux

For a player release, confirm the public host matches the client before publishing [itch.io patch notes](../../docs/PATCH_NOTES.md).

The private server bundle targets Ubuntu 24.04 x86-64. It runs the native campaign and Go account service without a window system. Use the matching Windows itch client. The public account service uses TCP 38120 by default and the native campaign stays on loopback.

Verify the downloaded checksum and extract the archive. Start with a fresh private data directory for an isolated server. Use the account service as an unprivileged user.

```sh
sha256sum -c Dangerous-Cavern-0.22.0-linux-x86_64-server.tar.gz.sha256
tar -xzf Dangerous-Cavern-0.22.0-linux-x86_64-server.tar.gz
cd Dangerous-Cavern-0.22.0-linux-x86_64-server
state="$HOME/.local/state/dangerous-cavern-test"
mkdir -m 700 -p "$state"
./dangerous_cavern_accounts setup --profile-dir "$state" --config "$PWD/multiplayer.json" --address 127.0.0.1:38120
./dangerous_cavern_accounts server --profile-dir "$state" --config "$PWD/multiplayer.json"
```

The example JSON shows the expected fields. Setup writes the certificate fingerprint and creates the signing key in the private directory. For a test across machines, use the address the Windows test client can reach and an isolated network. Put that server's generated `multiplayer.json` beside the extracted Windows test client and account helper. Keep signing keys, feedback and account files in the test server's private directory.

Press Ctrl+C or send SIGTERM to the Go process. The account service stops admissions, asks the campaign to save final positions, reads the remaining save messages and waits for the child. A failed flush prints an error and exits unsuccessfully. Allow 8 seconds for shutdown. An external service manager must send its first stop signal to the Go parent and give it time to finish. Linux profile writes sync the file and then its parent directory. The profile lock prevents two services from writing the same private directory.

The private `last-player.utc` file's modification time records recent occupancy without retaining identities.

## Watch a dungeon run

| Option | What you get |
| --- | --- |
| `server` or `server --headless` | Normal dedicated host, minute heartbeat on stdout, no extra files or UI. |
| `server --headed` | Live terminal dashboard in this window. Ctrl+C stops the server and saves progress. |
| `--log` | Add the readable `runtime/server.log` for starts, stops, player count changes, travel, hunt changes and minute summaries. |
| `--trace` | Add `runtime/trace.jsonl` for a UTC snapshot every 120 simulation ticks, plus lifecycle events. |
| `monitor` | Follow the private trace from another terminal. Ctrl+C here closes just the view. |

Both file options work with either mode. Files live under the private profile directory. Each rotates at 8 MiB and keeps two backups. The records contain aggregate counts and timings. They omit player names, Discord IDs, addresses, tickets and save contents. An existing server needs the updated account service and native host together before it can emit the new records.

The dashboard shows five slots, tick time, the recent p99 trend, Brook and cave population, the hunt, Hollow Hart phase and five passages. Filled circles show open passages. A connection can occupy a slot before its character enters a world. Tick p95 and p99 cover the most recent 1,024 simulation ticks at most. The target is 8.333 ms at 120 Hz. Confirm p99 measures server command processing from queue entry through the receipt, excluding network round trips. Queue max is the highest observed wait in ticks since startup. Sim time counts processed ticks, so it can drift from wall time if the server falls behind.

The monitor runs in its own process and opens no network port. Each output has a separate 16-record queue. If a destination stalls, its samples can be dropped while the others continue. Check **Output drops** and **STALE** when investigating a gap. `--once` prints a single table. `--plain` disables terminal controls. Set `NO_COLOR=1` to keep live updates without color.

For an interactive playtest, start the server with the monitoring flags in place of the ordinary server command above. No graphical desktop is required.

```sh
./dangerous_cavern_accounts server --headed --log --trace --profile-dir "$state" --config "$PWD/multiplayer.json"
```

For a persistent host, use `--headless --log --trace` under your service manager and open the monitor from a separate login. Set `state` to the same private directory in each shell.

```sh
./dangerous_cavern_accounts monitor --profile-dir "$state"
./dangerous_cavern_accounts monitor --once --follow "$state/runtime/server.log"
```

## Restart checks

For a restart test, use an isolated account and change both progress and location. Restart the service and verify the character returns to the same safe spot. A new host session resets active hunts, ordinary shortcuts and temporary supplies.

Keep the live Windows instance active during qualification. A machine move requires testing the actual destination and coordinating backups, routing and the client version. A Windows DCP6 profile can be copied to a private Linux fixture with the same Discord application ID. Move live account data only when the old writer has stopped.
