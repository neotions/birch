# Bit Titans 0.20.4 · City Roam and Domination

Update the client and server bundle together. All three rooms require the matching map and mode protocol. The 15-second join ticket and 15-second online lobby run independently. The first valid loadout starts the lobby. The server runs the five-second opening and all subsequent map changes.

Use matching 0.20.4 client and server bundles. One account service starts three native hosts on loopback. City Roam has five human slots. Domination has twenty-four pilot seats (12v12), filled by bots between human visits. The three rooms have separate admission tickets, occupancy and simulation state. Domination starts randomly on Downtown or New Eden and alternates between them. New Eden 24/7 has its own 24 seats and alternates Domination with Team Deathmatch. Both competitive rooms stay in daylight. The launcher's lighting setting and the headed City Roam monitor apply to City Roam.

Extract the server ZIP on the Windows account used for setup. Open **Start-BitTitan.cmd** and choose the Roam map and lighting before the server starts. At the first prompt press **D** for Downtown or **E** for New Eden. At the second prompt press **D** for day, **N** for night or **C** for a continuous 14-minute cycle. The launcher starts in daylight after 15 seconds without input.

For unattended launch, run `.\bittitan_accounts.exe server --map eden --time night` from this directory. The map options are `downtown` (default) and `eden`. Restart to change the map. Valid lighting modes are `day` (default), `night` and `cycle`. Add `--headed --log --trace` for the same diagnostics as the launcher. The host broadcasts the mode and simulation tick to all clients, including late joins. Ctrl+C stops the host. Restarting resets the match and clock.

The public endpoint is **dangerous-cavern.squadserver.net:38121**. Forward **TCP 38121** to this PC and allow incoming connections to the extracted **bittitan_accounts.exe** on that port. Restrict incoming addresses to your players where practical. DC keeps TCP 38120. The native bittitan_host.exe listens only on loopback and starts automatically. Leave the Discord browser callback on local port 51234. Bit Titans uses its own public Discord app (`1583534967881736416`) with redirect `http://127.0.0.1:51234/callback`. Both games share local callback port 51234, so finish one sign-in before starting another on the same PC.

Run `.\bittitan_accounts.exe status 0.20.4`, `.\bittitan_accounts.exe domination-status 0.20.4` and `.\bittitan_accounts.exe eden-status 0.20.4` from the client directory to check the version, connection and occupancy. Local checks on the host bypass DNS. Check from another network to verify the router forward. To join, use **Multiplayer → City Roam / Discord** or select **Domination / Discord** or **New Eden 24/7 / Discord** in the game. LAN guest invites are a separate, local mode.

## Competitive accounts

Domination and New Eden 24/7 share a private SQLite identity store. Before the
first competitive Discord sign-in, set **Multiplayer → Pilot name**. Successful
verification claims that name permanently, even if the ticket expires before
deployment. Names use 3–16 ASCII letters, digits, underscores or hyphens with
at least one letter or digit. Capitalization is preserved. Two accounts cannot
claim names that differ only by case.

A returning account uses its stored name even if the local pilot field differs.
The competitive host receives the internal account number and stored name.
City Roam, LAN and offline play do not reserve names. This version saves
identity only. Match scores still expire with the session.

The service stores `bittitan-accounts.sqlite` under
`%APPDATA%\Birch\BitTitan\Server` on Windows and
`$XDG_CONFIG_HOME/Birch/BitTitan/Server` on Linux (normally
`~/.config/Birch/BitTitan/Server`). Keep the database private. For a backup,
stop the service cleanly and copy the database to protected storage. For a
restore, stop the service, retain a separate copy of the current database,
and restore the backed-up file before starting. A missing file creates a new
registry. Do not delete it during a gameplay reset. An unsupported schema
prevents startup.

The Go module vendors the SQLite driver and its embedded runtime for offline
builds with CGO disabled. Run `go test -tags bittitan -count=1 .` and
`go test -count=1 .` in `services/dcaccounts`. Set `BITTITAN_TEST_NATIVE_HOST`
to the absolute Release host path to exercise both real competitive ticket
pipes with simulated Discord responses.

## Linux dedicated build

Build the `bittitan_host` target with `BIRCH_DEDICATED_SERVER=ON`. Keep
`bittitan_accounts` and `bittitan_host` in the same directory. Run commands
from that directory as the account that owns the server data.

For a new, local-only server, `./bittitan_accounts setup --address 127.0.0.1:38121`
creates the private identity and the public `bittitan-multiplayer.json`.
For an existing server, restore its matching settings and private data before
starting it. The default private directory is `~/.config/Birch/BitTitan/Server`
or `$XDG_CONFIG_HOME/Birch/BitTitan/Server` when set.

Start with `./bittitan_accounts server --map eden --time day`. The account
service launches the native hosts over private pipes. Clients need the matching
version and public JSON. Keep the private directory out of client bundles.

## Airspace checks

The source checkout includes a headless check named `bittitan_airspace_tests`. Build and run instructions are in `games/bittitan/README.md`. To check a running session, join with a matching client and press **F3**. Each public and private payload has an independent 4,096-byte limit. **F6** records the received sizes and local air counts to the client's traces. **F7** marks an event such as joining during an orbit. These client diagnostics are separate from server logs.

## Investigating disconnects

The launcher enables server diagnostics. With `--log`, look in `%APPDATA%\Birch\BitTitan\Server\runtime\server.log`. With `--trace`, the same events appear in `trace.jsonl`. No player recording is required. Match the `transport` entries by `connection` number within one server run. Numbers restart when the server starts. Normal `join` and `leave` lines still describe changes in the total player count.

- The relay records the first operation to end. `first=client_read reason=eof` means the client side closed the stream. This can happen on a menu exit or after a client error. `reset`, `timeout` and `aborted` identify transport errors. `os_code` gives the system error number when available. `host_read` and `host_write` refer to the private link to the native game host.
- The native host records admission, rejection and closure. Look for `native=protocol`, `native=handshake_timeout`, or a socket error. An EOF here can follow the relay closing the connection. `deployment` uses the menu numbers, including 4 for Dart and 6 for Goliath. `flying=1` indicates an aircraft off the ground. `last_input_seq` is the last accepted game input.
- Check `input_idle_ms` and `output_idle_ms` for time since the relay last forwarded bytes in each direction. Maximum gaps and client write time cover the whole connection. They measure relay activity, not delivery to the screen. `queued_bytes` and `queue_drops` refer to the native send queue. The heartbeat's `dropped` field counts diagnostic records only.

The connection records omit addresses, player names, account IDs, credentials and packet contents. To run the isolated flight disconnect check from `services/dcaccounts`, set `BITTITAN_TEST_NATIVE_HOST` to the absolute path of the Release `bittitan_host.exe` and run `go test -tags bittitan -count=1 -v -run TestBitTitanNativeFlightDisconnect .`.

## Updates and backups

Keep `%APPDATA%\Birch\BitTitan\Server` private. Back it up before moving hosts. It contains the server identity and optional runtime diagnostics. The client pins this identity through bittitan-multiplayer.json. A replacement key requires new client settings. Keep DC's folder and settings separate.

Build the Windows Release target `bittitan` with Go installed. On first setup, run `.\bittitan_accounts.exe setup` in the canonical Release directory. This creates the private key and public JSON. Package with `scripts/package-bittitan-itch.ps1` from the checkout root. Update the client and operator packages together. Only publish the client.

Use `.\bittitan_accounts.exe monitor --once --plain` for a snapshot while tracing. The dashboard shows host ticks at 120 Hz and the simulation advances at 60 Hz. Profiles, DC campaign saves and Discord tokens are never included in the bundle.

## Experimental pilot calibration

The host runs pilots locally by default. In live Domination the last three
bot pairs on foot can reinforce threatened friendly flags, prefer their own
lanes or move on after securing a point. They review every two seconds.
A pilot keeps using the existing sight, cover, weapon and movement code.
The same controller input path drives both local and assisted bots.

### Compare controller inputs

Set `BITTITAN_PILOT_METRICS=1` on the account server and capture its standard
error in a private file. At results the host writes two PILOTS1 lines, one
each for bot and human control. Other service logs can contain unrelated
information. Keep them private. From the repository root run

```sh
python3 games/bittitan/pilot_calibration.py < host.stderr
```

Keep one build and advisor configuration per dataset. The script separates
maps, modes and baseline burst settings. Movement, firing and sprint are
fractions of living on-foot input ticks. Slides and grapples are requests
per pilot-minute. A request can fail. AR holds count consecutive fire ticks
with the standard rifle selected, ending on release and capped at 120 ticks.
One tick is 16.7 ms. These aggregates weight longer sessions and frequent
shooters more heavily. They cannot identify individual players or estimate
reaction latency, hit rates or typical skill on their own.

After 100 completed AR holds in each population the tool suggests at most
one tick toward the human median with a one-tick dead band. This is an
experimental guardrail. Review the quartiles, gather several independent
rounds and test the candidate on separate matches. Change the compile-time
PilotProfile in pilot_tactics.hpp only after review. Keep the first-burst
fixture in sync with intentional profile changes. Rebuild and run the host
with `--pilot-check` and `--domination-check`. No live or automatic writes occur.

### Optional Gemini team priorities on Linux

With the same dedicated user on both processes, set BITTITAN_PILOT_SOCKET
to the same absolute socket path in a private directory. In a separate
terminal with GEMINI_API_KEY set only for the helper, run

```sh
export BITTITAN_PILOT_SOCKET="$XDG_RUNTIME_DIR/bittitan-pilots.sock"
python3 games/bittitan/pilot_advisor.py
```

Export that socket path when starting the account service too. Use a separate
socket per host for independent throughput. The helper uses Python 3 standard
libraries and is run from source. A stale socket after a forced exit needs to
be removed before restarting the helper. Leave the path unset to disable it.

Each occupied live Domination host with a reserve bot without a Titan sends
at most one sample per five simulation seconds within a round. The helper
sends scores and five flags' ownership, progress and contest states to the
Gemini Decisions API. One potentially billable request covers both teams.
No names, positions, replays or calibration data leave through this path.
The host never waits for a reply. It drops replies at 90 ticks, expires
priorities at 300 ticks from sampling and resets on round change. Existing
local commitments can persist until the next review. The advice adds weight
to one eligible flag per team. It cannot choose inputs or aim.

Run `python3 games/bittitan/test_pilot_tools.py` for offline helper tests.
