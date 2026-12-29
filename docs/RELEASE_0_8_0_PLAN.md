# Birch 0.8.0 and the unified 0.22.0 release

This is the approved plan and its starting assumptions. See the
[integration record](RELEASE_0_8_0.md) for implemented behavior and
the [operator walkthrough](../replicas/bit-titan/RELEASE_0_22.md)
for the handoff. The operator controls Kubernetes and production.

**One release on `main`.** All participating agents' changes belong to
one coordinated update. Birch, Demo and Fabric target **0.8.0**. Bit Titans
and Dangerous Cavern target **0.22.0** across their clients, native servers
and Go helpers. Build, packaging, reporting and deployment changes are part
of this same release. The phases below organize work within that release.

**Make one release decision.** Record one integrated source revision and
one checklist covering both games, the engine and the release artifacts.
Keep separate packages for each product and platform. Hold the whole
release if a required check fails or a package contains stale binaries,
metadata, assets or connection settings. No build, publication or deployment
is certified by this plan.

## Version targets

| Component | Source when planning began | Target | Where the version enters the build |
| --- | --- | --- | --- |
| Birch engine, Demo and Fabric | 0.7.1 | 0.8.0 | [Root CMake project](../CMakeLists.txt) |
| Bit Titans client, host and accounts | 0.21.1 | 0.22.0 | [Bit Titans CMake](../games/bittitan/CMakeLists.txt) |
| Dangerous Cavern client, host and accounts | 0.5.1 | 0.22.0 | [Root game version](../CMakeLists.txt) and [campaign targets](../cmake/NativeCampaign.cmake) |

The starting values came from the shared checkout on `main` at `3248e3f` with
edits in progress. Record the actual source revision and local changes for
each candidate. Keep each game's binaries, public settings and assets in
its own package. Keep private account data out of release artifacts.

## Working together

- Coordinate shared CMake, Go, packaging and manifest edits with other active
  contributors. Keep work in this checkout and use `build/windows-release/Release/`
  for Windows builds. Preserve the Fabric entry point.
- At handoff, record the changed paths, affected clients and servers, any
  compatibility impact, checks run and remaining gaps. Keep release versions
  separate from network protocol, save format and asset pack revisions.
- Preserve the [existing K3s baseline](../replicas/bit-titan/PLAY_K3S.md)
  for comparison. Track the candidate image, expected room status versions
  and source revision together.

## Implementation order and ownership

This is the proposed work order. The roles describe responsibility for an
edit, even when one person covers several roles. The checks below are
planned. No phase is marked complete.

| Phase | Lead | Deliverable | Ready to continue when |
| --- | --- | --- | --- |
| 1. Audit and agree on interfaces | Researcher and integration lead | Current request paths, ownership, failure cases and compatibility plan | One guest and one account can be traced from launch through join, reconnect and shutdown. The Go and C++ owners agree on the data exchanged. |
| 2. Build independent pieces | Go, Birch networking and game developers | Account storage and service boundaries, an opt-in group API, and a flat Roam layout | A profile loads with no room or ticket. A session can leave one of two groups. Roam has level ground and matching collision. |
| 3. Connect the real game paths | Bit Titans client and native host developers with the Go owner | Sign-in, profile rename, room checks, roster transport and the updated Play menu | Matched builds pass the two-room and account cases below. An unchanged game still works with groups disabled. |
| 4. Qualify the combined candidate | Integration lead and independent reviewer | One source record, matching game builds, package checks and a Linux image digest | All participating updates and required local checks pass. Record results, skips and gaps before touching `patelserver`. |
| 5. Hand over and rehearse | Deployment operator and reviewer | Verified recovery copy, independent `bit-titans` access and a private rehearsal | Both rooms, account recovery, restart and rollback work on temporary storage. Retire only verified redundant Bit Titans jobs and files under `john`. |
| 6. Verify production and the unified release | Deployment operator and release lead | Fresh production identity and database, final Windows archives and one release record | The package fingerprint matches production, both rooms answer externally and all required checks for Birch and both games pass. Record the first real login separately from the empty database check. |

### Where work can overlap

- **Phase 1** begins with the actual shared checkout. Record the revision,
  modified files and required untracked sources. Reconcile ongoing work
  with its owners. Preserve the version table above as a starting snapshot.
  Capture the [pilot and menu baseline](#pilot-and-menu-compatibility)
  after the other contributors hand off and before integration edits.
  Agree on the sign-in attempt ID, cancel and retry behavior, room instance
  identity, name reservation checks and roster limits before splitting work.
- **Phase 2** can proceed in parallel after those decisions. The Go owner
  handles `services/dcaccounts`. The networking owner handles `birch_net`
  and its fixtures. The game owner can prepare Roam geometry separately.
  The integration lead owns CMake, version inputs, reporting and packaging.
  Track internal Go package sources in both helper build rules.
- **Phase 3** has two shared edit areas. One client owner coordinates
  `start_menu.hpp`, `pause.hpp`, `play.cpp`, `profile_client.hpp`, local
  presets and control tests. One host owner coordinates `basin.cpp`,
  `host_main.cpp`, snapshot code and protocol fixtures with Go and Birch.
  Pair both ends of each protocol change in the same handoff.
- **Phase 4** starts after all contributors report their paths, checks
  and remaining risks. Serialize builds in the canonical checkout. Verify
  the Demo and Fabric entry points, both game clients, native hosts and
  Go helpers, Cavern packages and Bit Titans install components. Build
  the Linux image from that same source. The production fingerprint first
  exists in phase 6. Use separate test settings during rehearsal.
- **Phases 5 and 6** follow the [guided handoff](#bit-titans-0220-on-k3s).
  The operator explains each change and checks the observed result before
  proceeding. Keep package preparation separate from external publication.

### One release record

The integration lead records the source revision, included agent changes,
component versions, package checksums, image digest, verified public
fingerprint and test results together. Recheck any affected evidence if
the source changes. The independent reviewer checks both a successful
case and a rejected or unchanged case for each changed contract. Record
compilation, automated tests, live Windows play, extracted package runs
and cluster checks separately. Boot each packed game from an unrelated
working directory. See [Engineering standards](ENGINEERING_STANDARDS.md).

Reconcile the two Windows packager defaults, the Linux Cavern version and
engine metadata, report validation, workflow settings and K3s image and
readiness versions against the same candidate. Confirm the actual asset
pack revisions independently. Preserve previous report formats that still
need to be read. A version in CMake alone cannot verify an archive.

### First checks for integration

1. **No room selected.** Load an existing profile and create a new one with
   no native room available. Count zero ticket requests. Delay a background
   profile reply until after starting or canceling sign-in. That reply must
   never close the current form or submit a canceled choice.
2. **Fresh identity, reused local ID.** Give two different installations
   the same numeric account ID in isolated fixtures. Scope local presets,
   active profile and queued writes to the server identity and account
   before restoring them. Preserve older local records without uploading
   them to a different account. Repeat this check during rehearsal.
3. **One party and one team.** Use a game-defined action in a network test
   with a real host and three clients. Check the roster on each client
   and count host events. No new party interface or HUD text is required.
   Test at maximum supported occupancy through actual serialization.
4. **Failure and recovery.** Fail a placement request, terminate one native
   room and restart the Go program in separate isolated checks. Record
   which players stay connected, whether profile access works and which
   old sessions and tickets become invalid.

## Multiplayer planning

The first milestone is an audit of user accounts, room selection, gateway
routing and native game servers. Trace sign-in, admission, reconnect and
shutdown. Define who owns each state change before planning K3s changes.

### Separate account, matchmaking and gateway code in one deployment

**Audit first, then refactor for 0.22.0.** Give each responsibility its own
interface inside the existing Go program. Deploy them together for Bit Titans.
Keep the native room hosts as separate C++ processes. The two games still
ship their own helpers.

Today the [Go gateway](../services/dcaccounts/host.go) routes Bit Titans
requests to two fixed rooms. Even [profile requests](../services/dcaccounts/profile_client.go)
use the Domination route. The [network diagram](../Networking%20Stack.md)
shows matchmaking as a future service.

| Responsibility | Boundary |
| --- | --- |
| User service | Verify account identity and support sign-in and profile access independently of room availability. |
| Matchmaking | Choose a compatible room for a new match or report that none is available. |
| Go gateway | Route connections and relay traffic to the selected room. Route session resumes back to the original instance. |
| Native game server | Check capacity, issue room tickets and own admission, active sessions and groups. |

**Proposed structure.** Use internal packages in the existing
[Go module](../services/dcaccounts/go.mod). Give profile requests a route
independent of Domination. Start with the existing two room destinations.
Verify account access with no room assigned. A failed matchmaking request
must leave active matches and groups alone.

**What can fail together.** Both native room hosts currently share a
shutdown path. If one exits, the gateway and the other room can stop too.
The proposed fix is to supervise each room separately inside the existing
Go program. Mark only the failed room unavailable and start a replacement
without restoring its lost sessions. Check gateway readiness separately
from each room's status. Both rooms must still pass before release.

The Go process remains a shared point of failure. Consider independent
services when an account update must leave live matches connected, or
when room capacity needs to scale separately. Separate programs would also
need a way to communicate across processes and recover from interrupted
requests. Keep one owner of the account database in either design.

### Preparing for distributed services and storage

**Keep SQLite behind a storage interface for 0.22.0.** The Bit Titans user
service owns one local database on persistent storage. Today the
[identity store](../services/dcaccounts/identity_bittitan.go) uses one
SQLite connection. The [career store](../services/dcaccounts/career_bittitan.go)
uses the same database for sessions, classes, progression and reward
receipts. Keep SQL, file paths, locks and transaction handles inside the
SQLite implementation. Matchmaking, the gateway and native rooms use
account operations through the user service.

**Proposed storage operations.** Look up a verified identity, claim or
rename a pilot, restore a session, save a class at an expected revision
and apply a reward once. A rename either saves the new name or leaves the
old one intact. Save a reward receipt and its XP change in one transaction.
Test these guarantees through the interface so a future store can run the
same checks.

**Measure before migrating.** Keep one writer for this release.
Rehearse simultaneous sign-ins, renames, class saves and end-of-round
rewards from both rooms. Record peak writes, wait time, errors, backlog
and the 95th and 99th percentile response times. Use those results and
recovery tests to decide when to evaluate PostgreSQL. Sharding remains
a future option.

| If the problem is… | Evaluate this next |
| --- | --- |
| One room is full | Add compatible room instances and a way to locate each one. Retain the original instance for a reconnect. |
| Independent releases or scaling | Separate account and matchmaking services behind their existing interfaces. Define timeouts, retry behavior and which service owns each outstanding request. |
| Multiple account workers or sustained write queues | Evaluate a server database such as PostgreSQL. Avoid sharing a SQLite file across nodes. |
| Recovery from losing a node | Test replicated storage or database failover, independent backups and a restore on another node. |
| One database still cannot meet measured write or storage needs | Consider sharding player data by stable account ID. Test routing and moving accounts between shards before rollout. |

**What could be split.** Keep each pilot's career, class revisions, pending
awards and receipts together. A repeated reward receipt must apply XP only
once, including after a retry or shard move. Give each account an ID that
is unique across all partitions. Preserve existing IDs during migration.
Keep one authoritative lookup for Discord identities and case-insensitive
pilot name claims, including renames. Define how a saved session finds the
right account before reading its career. Live groups stay in the native room.

For example, two account workers could receive `Falcon` and `FALCON`
at the same time. Only one may win across the entire game. The other
player keeps their current name. Rehearse restoring accounts and comparing
IDs, name ownership, class revisions and XP before switching databases.
Keep the old store recoverable until the results agree.

**Audit before moving writes between machines.** Today the
[Go reader](../services/dcaccounts/campaign.go) generates part of a reward
receipt when it opens a pipe. If a future replacement reader replays the
same event, that part could change. Have the issuing room supply a stable
event identity before adding remote retries. Verify that replaying a reward
after a reader restart credits it once, while the same sequence in a
different room counts independently. Also account for the gateway key,
feedback files and in-memory connection grants when moving processes.

See [SQLite's guidance on concurrent writers](https://www.sqlite.org/whentouse.html)
and [PostgreSQL's replication overview](https://www.postgresql.org/docs/current/high-availability.html).

### Pilot and menu compatibility

**Preserve the recent Bit Titans changes in this same release.** Use the
working pilot and menu features as the baseline, including new source,
generated icon inputs and tests still awaiting handoff. Compare the
baseline with the integrated build in phases 3 and 4. Hold the release on
an unexpected change. Keep the intentional changes to modes, sign-in
order and profile renaming separate in the comparison.

| Area | What must remain true | Regression check |
| --- | --- | --- |
| Pilot handling | Existing movement, aiming, recoil, grapple charges, boarding and dismount behavior stay intact. | Repeat [pilot checks](FPS_BIBLE.md) before and after integration, including input replay through reconnect. |
| Heroes and groups | Doc, Ghost, Echo, Pixel, Pyro and Dexter retain their abilities, timing and viewer rules. | Join and leave overlapping groups during an Echo scan and a Dexter jam. A party grants no extra sight or team access. Pixel's double gets no player membership. A roster refresh never resets a cooldown. |
| Five class presets | Preserve the Hero editor, selected kit, weapon and ordnance choices, class names and save revisions. | Rename a pilot with a pending class edit. Save, restart, reconnect and respawn. Check current and next-spawn kits separately. Older kits retain Doc. |
| Play and pause | Preserve the [current menu](../games/bittitan/UI_GUIDE.md), artwork transitions, focus, keyboard and D-pad order, hover previews, inert gaps and exit confirmation. | Check every retained card, Roam, cancel and return at both replay sizes. Check Training, Second Shift, map selection and featured direct join from their real entry points. |
| Sign-in | Keep the Discord button, circular avatar or initial, pilot name and Level shortcut. A profile rename is distinct from renaming a class. | Exercise long names, late replies, missing pictures, sign-out and account switching. Keep avatar data local to its owner. Cancel returns to the chosen mode without joining. |
| Firing Range | Temporary hero changes leave saved classes untouched. Q and a D-pad Down tap activate the ability. A 300 ms hold selects weapon 4. | Check the 299 ms and 300 ms cases, pause and grenade selection, then return from Roam and join a public room with the same saved class. |

**Menu dependency.** The [current menu](../games/bittitan/start_menu.hpp)
uses numeric indices for categories, focus order and artwork. Removing
the three retiring cards without remapping would point the old Firing
Range index at Quit. Bind the remaining actions consistently across
drawing, hit testing and navigation. Repoint tests for removed actions
while preserving their input and focus coverage. Keep internal loopback
fixtures and bot behavior in other modes.

**Source comparison during planning.** A read-only model of the current
[C++ loadout encoding](../games/bittitan/domination.hpp) and
[Go validation](../services/dcaccounts/career_bittitan.go) found the same
960 legal combinations across codes 0–3839. The 720 original combinations
and 240 sticky combinations were disjoint. The appended range starts at
2880. The native and Go fixture protocol identifiers both read `0x42546f`.
Repeat against the integrated revision. This comparison did not execute
the game or its tests.

Run `TestHeroKits`, `TestHeroServerIsolation` and the avatar tests, then
verify the full C++ → Go save → restore → C++ path, including invalid
values. Check both [live loadouts](../games/bittitan/domination_wire.inc)
and private per-viewer effects when rosters change. Keep loadout codes
stable if further heroes are added. The existing Go helper already scopes
local owners by server fingerprint and account. Preserve that behavior
and check the last locally displayed class offline before sign-in as
well as what gets uploaded after the server reset. Keep the profile
reply's 15 weapon XP values and five class records aligned in C++ and
Go. Removing an AI menu statistic must not shift those fields. Check
that a missing or oversized optional avatar leaves the profile usable.

### Bit Titans modes for 0.22.0

**Remove Play vs AI and LAN for this release.** Remove the AI category,
LAN hosting and direct LAN joins from Play and pause. Check the invite,
command line and saved launch paths as well. Remove the Play vs AI XP
allowance from Career. This decision concerns Bit Titans play modes.
Keep the public Domination queue, featured room and shared networking
support used by other games and tests.

**Add Roam on a superflat map.** Start the pilot on one level surface
with matching visible ground and collision. The proposed first version
is solo and works offline. Use normal pilot movement and the existing
pause and exit controls. Leave out bots, objectives, timers and XP.
Use a distinct layout because the [existing roam layouts](../games/bittitan/arena.hpp)
load Downtown or New Eden. This proposal needs no additional K3s room.

**Private Match assumption.** The [current lobby](../games/bittitan/pause.hpp)
offers direct invites, same-PC hosting and LAN hosting. Hide the Private
Match entry for the release and keep same-PC hosting available to internal
tests. Preserve the [ticketed join path](../games/bittitan/play.cpp) shared
with public matches. Move the Domination status check from the direct
lobby to the public queue so it can detect full rooms and version mismatches
before sign-in. Treat training and Second Shift as separate modes.

### Bit Titans account creation and sign-in

Review the whole path from choosing a mode to seeing which pilot is active.
The [helper](../services/dcaccounts/profile_client.go) asks everyone for a name
before Discord verification. For a returning player the [account store](../services/dcaccounts/identity_bittitan.go)
restores the original name even if the player typed something else.
The retiring direct lobby also accepts a name that the host replaces with
a numbered label. These findings come from source inspection.

**Sign in only when needed.** Open Play immediately and restore a valid
saved session in the background. Guests can use training, the firing range
and local classes. Prompt when the player chooses
an action that requires an account, such as joining a public room. A full
room should never force a signed-in player to sign in again.

**Discord is the only sign-in method for Bit Titans.** The user service
uses the [verified Discord ID](../services/dcaccounts/discord.go) to find
the Bit Titans account. Bit Titans owns the pilot name and career. Keep
Discord credentials and usernames out of game clients and group rosters.
Players can still use the guest modes above.

**Proposed account flow.** Verify Discord first. Return an existing pilot
immediately. Only a new player needs to choose and confirm a unique pilot
name. Keep the form open on a taken name so the player can retry without
signing in again. Resume the selected mode after success.

**Allow pilot renames through the profile.** Check availability using
the same case-insensitive rule as initial creation. A failed rename keeps
the previous name. A successful rename preserves the account ID, career,
classes, saved sign-in and group memberships. Update the permanent-name
wording in the [player guide](../games/bittitan/README.md) and
[hosting guide](../games/bittitan/HOSTING.md) when this ships.

**Release a former name after its last use.** When Falcon becomes Nova,
reserve Falcon against claims by other accounts until every room ticket
and game session using Falcon has ended. A ticket redeemed for a session
keeps the reservation continuously. Disconnect grace and a successful
resume count as continued use. A remembered sign-in alone does not hold
the old name. If nothing uses it, another account can claim it immediately.

**Proposed coordination for two rooms.** Save the rename and reservation
together. Order ticket issuance against the rename so new requests get
the current profile name. For a claim on a reserved name, check the
original room instances for both [pending tickets and sessions](../games/bittitan/basin.cpp)
after earlier issue requests have settled. The [room protocol](../games/bittitan/host_main.cpp)
needs a specific check because a player count cannot establish this.
Keep the reservation during uncertainty. A confirmed room exit ends its
uses. Recheck the reservation version and assign the name atomically
once all uses are clear. Unrelated profile operations remain available.

The [profile client](../games/bittitan/profile_client.hpp) can open Career
during a background restore if guest classes need importing or presets
conflict. Preserve those edits and offer to resolve them when the player
opens Classes or Career. Check that a late reply leaves local play alone.

The user service can handle verification, profile lookup and name claims
before any room is selected. Canceling before confirmation should leave
no account or reserved name. A lost reply after confirmation should let
the same player recover their pilot on the next sign-in.

### Groups within a game server

Birch's proposed API lets games create and disband groups, manage and query
membership, and observe membership changes. Group messaging is out of scope.

Each running native game server owns its groups. A player moving from
Domination to the featured room keeps their account and leaves their group
behind, even when both rooms share one Go endpoint.

Any admitted player session can join a group, including a guest. Games
define party rules and can require a verified account where needed.

Clients request changes through game-defined actions and see read-only
rosters. The game validates each request on the native server and calls
Birch to apply approved membership changes.

Groups can overlap. A player can leave a party and stay on the same team.
Each game decides which memberships are mutually exclusive.

Each group can keep its roster on the server, share it with members or
show it to everyone in the room. The server emits one event for each
committed membership change. Clients receive only the latest rosters
they are allowed to see.

Membership lasts through the host's existing reconnect window unless the
game removes the player or disbands the group. A new session starts with
no memberships, even if the player uses the same account.

**Agree on the transport before integration.** The [current encoder](../engine/src/net_loopback.cpp)
clips each public and private game payload to 4,096 bytes. Bit Titans also
ignores old or equal game revisions. Prove that the latest authorized
rosters, including an empty view after revocation, arrive on resume even
if the game tick is unchanged. Use an explicit opt-in format with bounded
sizes and independent roster freshness. Reject an oversized update before
it can corrupt a snapshot or leave a partially updated roster. Keep the
existing game wire format intact when the feature is off.

## Bit Titans 0.22.0 on K3s

**Public release after integration.** Complete and verify the coordinated
0.22.0 and Birch 0.8.0 updates before starting setup on `patelserver`.
Walk through the deployment with the operator. For each step, show which
machine and login are in use, what the command changes, the expected
result, and how to stop or recover if the result differs.

The first deployment task on `patelserver` is to move Bit Titans operations
to the dedicated `bit-titans` Linux account. The [previous deployment guide](../replicas/bit-titan/DEPLOY.md)
is historical. Verify the active deployment, storage and any direct Linux
profile before cleanup.

Protect uncommitted work and verify a recoverable backup of the old
installation. Verify the new login and access before retiring redundant
Bit Titans files and jobs under `john`. Preserve unrelated files
and deployments.

**Rehearse privately.** Use a temporary test profile, key and volume. Test
sign-in, both rooms, a reconnect, a restart and a recovery. Record the
tested image digest. The [lab manifest](../replicas/bit-titan/domination.yaml)
advertises `127.0.0.1:38122` and the [gateway](../services/dcaccounts/multiplayer.go)
binds to loopback for that address. An SSH tunnel can reach the lab.
An ordinary release client needs a public route.

**Start fresh on 0.22.0.** Use a separate, empty volume and generate a new
production identity. Deploy the tested image without copying old or test
accounts, names, sessions or progression. Keep one writer per profile.
Windows clients need the production settings and a fresh sign-in.

**Trace a public connection.** The [Windows package](../scripts/package-bittitan-itch.ps1)
currently targets `bit-titans.squadserver.net:38121`. Verify DNS and
the existing owner of that port. Route TCP to the Go gateway and keep the
native room sockets private. Check that the extracted package contains
the production address, Discord application ID and actual production
fingerprint. Keep the private key on the server.

**Finish the Bit Titans packages after setup.** Export the fresh public
settings while general access is closed. Compare the values in both the
client and dedicated server archives with the production export and record
their SHA-256 checksums. The [main workflow](../.github/workflows/bittitan-main.yml)
requires the production export and independently verified fingerprint.
[Windows promotion](../games/bittitan/ITCH.md#publish-the-windows-client)
rejects a tested package if those settings have since changed. Validate from an
outside network under controlled access before general availability.

| Walkthrough step | Evidence to show |
| --- | --- |
| Check the running build | Compare setup and runtime image IDs, helper versions and storage mounts with the plan. |
| Check inside the pod | Both rooms report `ONLINE` for 0.22.0 through a local check independent of public routing. |
| Check outside the network | With SSH forwarding off, query both rooms from an extracted Windows package. Verify that the database is empty before the first production login. |
| Check the first real player | Sign in through Discord, claim a pilot and join. Explain what persists on the volume and what ends when a room stops. |
| Rehearse recovery | Restore the previous image, route, storage and matching client settings in isolation. Keep any new player data separate. |

In PowerShell from the extracted Windows package, the two status checks are

```powershell
.\bittitan_accounts.exe domination-status 0.22.0
.\bittitan_accounts.exe featured-status 0.22.0
```

Read both replies. An `OFFLINE` response can have a successful process exit.
Hold release if either room is offline, reports a version mismatch or uses
the wrong endpoint. Record the verified service names, commands, expected
output, log locations and recovery steps during the walkthrough.

## Focused verification commands

These examples assume the Windows Release preset is configured. Run from
the repository root after implementation. Use the full affected suites in
[Development](DEVELOPMENT.md) for the combined candidate.

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target net_package_b_tests net_lobby_tests birch_lobby_example bittitan_coop_acceptance_tests cavern_campaign_network_tests bittitan_host dangerous_cavern_host
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^(net_package_b|net_lobby|net_lobby_example|bittitan_coop_acceptance|cavern_campaign_network)$' --output-on-failure
.\build\windows-release\Release\bittitan_host.exe --capacity-check
.\build\windows-release\Release\bittitan_host.exe --domination-check
```

From `services/dcaccounts`, run `go test -count=1 ./...` and
`go test -tags bittitan -count=1 ./...`. Supply the absolute Release host
path in `BITTITAN_TEST_NATIVE_HOST` for `TestTwoRoomsShareTLS`,
`TestIdentityCompetitiveHandoff` and `TestBitTitanNativeMatchDisconnect`.
For `TestPackagedNativeAccountDrainAndRestart`, set `DC_TEST_NATIVE_HOST`
to the extracted Cavern host and `DC_TEST_NATIVE_CLIENT` to the canonical
`cavern_campaign_network_tests.exe`. Check verbose output for skipped tests.
The loopback co-op test alone does not exercise the public Bit Titans host.

For the pilot and menu comparison, rebuild the native client and keep
distinct evidence directories for each pass in the same checkout. Change
`baseline` to `integrated` for the second run.

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target bittitan bittitan_motion_tests bittitan_airspace_tests render_tests
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^(bittitan_motion|bittitan_airspace|render)$' --output-on-failure
$bin = 'build/windows-release/Release'
$pass = 'artifacts/bittitan-022/baseline'
& "$bin/bittitan_host.exe" --turn-check
& "$bin/bittitan_host.exe" --pilot-check
& "$bin/bittitan.exe" --check
& "$bin/bittitan.exe" --menu-check-small "$pass/menu-small"
& "$bin/bittitan.exe" --menu-check "$pass/menu-standard"
& "$bin/bittitan.exe" --playtest "$pass/pilot"
& "$bin/bittitan.exe" --domination-controls-check "$pass/lobby"
& "$bin/bittitan.exe" --fissure-views "$pass/match"
```

Compare native captures at 800 × 550 and 1280 × 720. Menu replays stop
before the pilot binding checks. Keep the full playtest and a separate
live Windows pass with mouse, keyboard and a physical controller.

## Candidate checks

- [ ] Record the pilot and menu baseline and comparison. List the intended
      differences and resolve unexpected changes before the shared release.
- [ ] Compare version output from each game client, native host and Go helper.
      Check both [Bit Titans](../scripts/package-bittitan-itch.ps1) and
      [Cavern](../scripts/package-cavern-itch.ps1) Windows packages, plus the
      game and engine metadata in the [Linux package](../scripts/package-cavern-linux.py).
- [ ] Check game identity as well as version. Both games will report 0.22.0.
      Verify that a helper or server from the other game cannot pass a
      compatibility check on the strength of that number alone.
- [ ] Verify that the [Cavern report collector](../services/dcreports/main.go)
      accepts the candidate game, engine and pack versions together.
- [ ] Follow [Development](DEVELOPMENT.md) for the affected targets. Verify
      that matching builds can join and that a mismatched build is rejected.
      Record automated tests, live play and extracted package checks separately.
- [ ] Run the Go tests with default tags and with `-tags bittitan`. Verify
      profile access with zero room ticket requests and a stable account ID
      in both rooms. Check that an edit in a new Go package rebuilds each
      affected helper through [CMake](../cmake/NativeCampaign.cmake).
- [ ] In the private rehearsal, distinguish a failed room selection, one
      native host exiting and the shared Go process restarting. Record
      effects on sign-in, the other room, reconnects and group membership.
- [ ] Exercise the storage interface against a temporary SQLite database.
      Race competing names, reject a stale class revision and replay a
      reward after reopening the database. Verify one name owner and one
      XP credit. Record write delays during simultaneous room completions.
- [ ] Launch with no saved session, an expired session, a valid session and
      the account service offline. Enter the firing range in each case without
      a browser prompt or an unexpected menu change.
- [ ] Check Play, pause, direct invites and launch options in the release
      package. Verify that neither removed mode starts. Update the
      [menu checks](../games/bittitan/controls_checks.cpp) and verify that
      both public rooms still accept ticketed joins.
- [ ] In the proposed offline Roam mode, move and jump across the map,
      check level collision, pause, exit and re-enter. Verify that it starts
      without signing in or creating a network room and awards no match XP.
- [ ] Check first sign-in, a name collision, cancellation and
      returning sign-in. Verify that a full room leaves the profile accessible.
      Test the first visit after the reset separately from a return visit
      to the same 0.22.0 installation.
- [ ] Sign in on a second PC with the same Discord identity after changing
      the Discord username. Verify that the same Bit Titans pilot and career
      return. A different Discord identity must open a separate profile.
- [ ] Rename a pilot, try a taken name, and check the saved profile after
      reconnect and a fresh join. Verify that changing the label produces
      no group membership event and does not reset progress or loadouts.
- [ ] Hold a ticket in one room and a session in the other during a rename.
      Exercise ticket expiry, redemption, reconnect grace and a delayed
      issue reply. Restart the helper without prematurely freeing the name.
      After all uses end, race two case variants and verify one winner.
- [ ] Remove a player from their only private group during reconnect grace.
      On resume, the client must clear the old roster. Verify that the server
      recorded one removal and that resuming produced no new join.
- [ ] For K3s, verify the deployed image, both room status checks and room
      isolation. Confirm the new server fingerprint and empty database
      before sign-in. Use a returning Windows client to check for unintended
      preset or reward imports when a numeric account ID is reused.
- [ ] Restart the candidate and verify that its new identity, newly claimed
      name and earned progress persist. Record local and cluster results separately.
