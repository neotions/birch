# Bit Titans hosting

## Olympus Assault in the development build

Build the client, host and account helper together from this revision. The published
0.23.0 binaries predate online Assault. The gateway starts a separate 12-seat
`bittitan_host --account-pipe --assault` process. Players share the existing account
service, server identity and public port. Assault has its own tickets, simulation,
objective updates and protocol `0x42547e`. The first arrival starts the match.
Open seats run bots. After the core falls or time expires, the room shows results
for ten seconds and starts the next match with connected pilots.

Use `bittitan_accounts assault-status` to check Assault independently. On a server
with the profile mounted at `/data`, add `--local --config /data/bittitan-multiplayer.json`.
A healthy empty room reports 0 of 12. The optional `--featured olympus` setting
launches a separate legacy playlist and has no role in enabling Assault.

Run `bittitan_host --assault-network-check` to exercise two clients via loopback.
For rehearsal, join from two Windows clients with separate accounts and confirm
both see the same capture progress and kill feed before promoting a build.

## Published 0.23.0 · Domination hosting

Use the matching 0.23.0 client, native host and account helper. Match protocol
`0x42547c` carries six individual rewards in the owner's snapshot alongside the
120-grunt roster, both ground convoys, heroes, public decoys, viewer-specific reveals,
grenades, selectable sidearms, headshot confirmations and multikills. Older match builds are incompatible.
Co-op uses `0x425479` and named squads
use `0x42547a`. The updated helper tracks 16 weapons and accepts both sidearms in saved classes.
Earlier class codes keep the Pistol. Run `bittitan_host.exe --pilot-check`
for hero and grenade behavior, `--turn-check` for throw replication and
`--capacity-check` for the full snapshot.

The local helper scopes account class caches and pending awards to the
server fingerprint and pilot ID. After a server identity change, sign in
again. Do not copy numeric account rows into the new profile. Guest classes
retain their separate local owner.

Use client and server builds from the same revision. The account service starts one 32-seat Domination host by default. Operators can enable a second featured room explicitly. The rooms have separate admission tickets, occupancy and simulation state. The first loadout starts a 15-second lobby followed by a five-second opening. Bots fill open seats.

Domination starts on either Downtown or New Eden and alternates between them. An optional featured room alternates Domination and Team Deathmatch on its selected map.

Open **Start-BitTitan.cmd** on the Windows account used for setup. Leave `BITTITAN_FEATURED` unset for normal play. Set it to a map name only to run the optional featured server for development. The live monitor follows the Domination host.

For unattended launch, run `.\bittitan_accounts.exe server`. Optional `--featured` selections are `olympus`, `eden`, `downtown`, `basin` and `fissure`. Add `--headed --log --trace` for launcher diagnostics. Stop with Ctrl+C and restart to change the featured map.

The public endpoint is **bit-titans.squadserver.net:38121**. Forward **TCP 38121** to this PC and allow incoming connections to the extracted **bittitan_accounts.exe** on that port. Restrict incoming addresses to your players where practical. DC keeps TCP 38120. The native bittitan_host.exe listens only on loopback and starts automatically. Leave the Discord browser callback on local port 51234. Bit Titans uses its own public Discord app (`1583534967881736416`) with redirect `http://127.0.0.1:51234/callback`. Both games share local callback port 51234, so finish one sign-in before starting another on the same PC.

Run `.\bittitan_accounts.exe domination-status 0.23.0` from the client directory. Use `featured-status` only for an explicitly enabled second room. The Play menu offers Domination online and Olympus Assault locally.

## Competitive accounts

One Go process runs the account service, matchmaking and gateway. The account
service owns a private SQLite database shared by enabled rooms. A pilot can
sign in, view a profile and edit classes even when neither room is accepting
players. A failed room restarts independently and loses its tickets, live
matches and resume grants. Restarting the gateway stops all enabled rooms.

Online play requires Discord. A returning player recovers their pilot.
New players confirm a pilot name after verification. Names use 3–16 ASCII
letters, digits, underscores or hyphens with at least one letter or digit.
Capitalization is preserved. Two players cannot claim names that differ
only by case. The profile allows renaming without losing career XP, weapon
progress or saved classes. Another player may claim a previous name after
all tickets and live or reconnectable sessions using it have ended in both
rooms. A failed room query keeps the name reserved until use can be checked.

Upgrade clients, helpers and hosts together. The private pipe now includes
a room instance identifier for reward receipts and a name-use query.
The native room receives the account number and pilot name only. A saved
sign-in grants no admission on its own. The room issues a single-use ticket.

The Windows helper protects the remembered session and its optional Discord
avatar path together with Windows DPAPI. A fresh Discord sign-in with the
updated account service supplies the path. Older saved sessions still work
and show the pilot's initial until the next sign-in. The helper downloads
the thumbnail from Discord in the background and sends pixels only to the
local menu. Sign out and back in to refresh a changed picture.
Sessions expire after 30 days. Sign Out revokes the current session online.
Offline play awards no competitive progress.
Keep pending reward records and receipts together when restoring the database.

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

Each successful [main build](../../.github/workflows/bittitan-main.yml) pairs a
Windows ZIP with `ghcr.io/neotions/bittitan:sha-<full-commit>`. The image
contains both the gateway and native host. Use the digest from the verified
`bittitan-build.json` for an exact pull, for example
`docker pull ghcr.io/neotions/bittitan@sha256:<digest>`. Provide writable
storage at `/data` for UID 10001. Keep the private identity and existing saves
on that volume. The image contains no production identity.

Neither [Windows promotion](ITCH.md#publish-the-windows-client) nor a registry
push deploys to K3s. The current deployment uses local images with
`imagePullPolicy: Never`. Check server compatibility separately before promotion.

Build the `bittitan_host` target with `BIRCH_DEDICATED_SERVER=ON` and `BIRCH_SCOPE=bt`. Keep
`bittitan_accounts` and `bittitan_host` in the same directory. Run commands
from that directory as the account that owns the server data.

For a new, local-only server, `./bittitan_accounts setup --address 127.0.0.1:38121`
creates the private identity and the public `bittitan-multiplayer.json`.
For an existing server, restore its matching settings and private data before
starting it. The default private directory is `~/.config/Birch/BitTitan/Server`
or `$XDG_CONFIG_HOME/Birch/BitTitan/Server` when set.

Start with `./bittitan_accounts server`. The account
service launches the native hosts over private pipes. Clients need the matching
version and public JSON. Keep the private directory out of client bundles.

The [0.22.0 operator walkthrough](../../replicas/bit-titan/RELEASE_0_22.md)
describes the original installation. Preserve the existing volumes and server
identity during an upgrade.

### Verify the 0.23.4 candidate

Before announcing multiplayer changes in [itch.io patch notes](../../docs/PATCH_NOTES.md), test the matching client on the public gateway and both rooms. Rehearsal alone cannot confirm public availability.

After a successful **Bit Titans main builds** run, use a fresh directory
with GitHub CLI access. Set `sha` to the full commit ID from the run.
These Bash commands download the candidate and verify the signed record
without changing the cluster.

```bash
set -euo pipefail
[[ ${sha:?Set the tested commit ID} =~ ^[0-9a-f]{40}$ ]]
gh release download "bit-titans-main-$sha" --repo neotions/birch
gh attestation verify bittitan-build.json --repo neotions/birch \
  --signer-workflow neotions/birch/.github/workflows/bittitan-main.yml \
  --source-ref refs/heads/main --source-digest "$sha" --deny-self-hosted-runners
jq -e --arg sha "$sha" '
  .repository == "neotions/birch" and .sha == $sha and
  .version == "0.23.4" and .engine_version == "0.8.1" and
  .zip == "BitTitan-0.23.4-windows-x64.zip" and
  (.image | test("^ghcr[.]io/neotions/bittitan@sha256:[a-f0-9]{64}$"))
' bittitan-build.json
jq -r '.sha256 + "  " + .zip' bittitan-build.json | sha256sum -c -
jq -r .image bittitan-build.json
```

On patelserver, record the current image references and back up state before
upgrading. Import the verified image into K3s under the printed digest first.
Use that same reference for both `setup` and `accounts` in one Deployment
update. Keep the existing namespace, selector, Service and PVC. Set these
labels on the Deployment and its pod template in the same update.

```yaml
app.kubernetes.io/version: "0.23.4"
birch.engine/version: "0.8.1"
```

Use `bittitan-rehearsal` first, then `bittitan-production`. Keep the namespace
and the `bittitan-state` claim across upgrades. Record versions in labels
and select the build by image digest.
Check the image, both binaries, gateway and a real client join before
scheduling the production restart. The Recreate strategy interrupts sessions.

```bash
ns=bittitan-rehearsal
sudo k3s kubectl -n "$ns" rollout status deployment/bittitan --timeout=120s
sudo k3s kubectl -n "$ns" get pods -L app.kubernetes.io/version,birch.engine/version
for exe in bittitan_accounts bittitan_host; do
  sudo k3s kubectl -n "$ns" exec deploy/bittitan -c accounts -- "/app/$exe" --version
done
sudo k3s kubectl -n "$ns" exec deploy/bittitan -c accounts -- \
  /app/bittitan_accounts gateway-status --local --config /data/bittitan-multiplayer.json
```
Use `gateway-status --local` for gateway readiness. Check `domination-status 0.23.4 --local`. Only check `featured-status 0.23.4 --local` when configured. Append `--config PATH` to each command
if the public configuration is outside the executable directory.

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
