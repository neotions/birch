# Birch 0.8.0 and both games at 0.22.0

The Windows candidate on `main` integrates the pilot and menu work at
`28b7efa` with the [unified release plan](RELEASE_0_8_0_PLAN.md). Public
launch is pending. The [operator walkthrough](../replicas/bit-titan/RELEASE_0_22.md)
starts with a read-only inventory under the new `bit-titans` login.

## What changed

- Birch exposes [opt-in room groups](DEVELOPMENT.md#groups-inside-a-game-server).
  The game authorizes actions. Admitted sessions can be in multiple groups.
  Roster visibility is configurable and expires with the session. There is no
  group chat, cross-room party or new party UI. Neither game enables the new
  transport by default.
- Bit Titans opens Play without a mandatory sign-in. Discord is the sole
  account provider. New players choose a name after verification and can
  change it through their profile. Old names stay reserved across outstanding
  tickets and connected or resumable sessions. Offline superflat Roam
  replaces the removed AI and LAN choices. Pilot training, Firing Range,
  Second Shift and both public rooms remain available.
- Both games keep separate clients, native hosts and Go helpers. Their
  release versions match. The native launcher and packaging checks verify
  game identity too. Dangerous Cavern keeps Brook 16 and Knockwater 6.
  The report collector accepts the new combination and older valid reports.

## Ownership and failure behavior

| Responsibility | Implementation | Effect of failure |
| --- | --- | --- |
| Account operations | [Account service](../services/dcaccounts/internal/accounts/service.go), [SQLite](../services/dcaccounts/identity_bittitan.go) and [career store](../services/dcaccounts/career_bittitan.go) | A failed profile request issues no room ticket. Name claims fail closed on an inconclusive room probe. |
| Room selection | [Matchmaking](../services/dcaccounts/internal/matchmaking/directory.go) | A missing or full destination leaves the other room and account access available. |
| TLS and request routing | [Gateway](../services/dcaccounts/internal/gateway/routes.go) and [account commands](../services/dcaccounts/account_gateway.go) | Profile calls require no running room. A tunnel grant stays tied to one instance. |
| Process lifetime | [Room supervisors](../services/dcaccounts/competitive.go) | A failed child loses its sessions and grants. It restarts independently. Stopping the Go process stops both rooms. |
| Tickets and simulation | [Native host](../games/bittitan/basin.cpp) and [private pipe](../games/bittitan/host_main.cpp) | A room supplies a stable reward instance and reports pending or current name use. Group membership remains local to one scheduler. |

The Go modules share one deployment and one SQLite writer. A server
fingerprint plus the stable account ID identifies local edits and credentials.
An owner mismatch during join requires a profile refresh. Replaying a
reward receipt cannot grant XP twice. Sharding and independent service
deployments remain future decisions.

## Windows evidence

The canonical build produced both clients, both hosts and both helpers
at 0.22.0. Demo and Fabric reported Birch 0.8.0. Both helpers rejected
a request intended for the other game.

| Check | Result |
| --- | --- |
| Network | All 13 package B tests passed. Three TCP clients exercised overlapping rosters, removal, session replacement and resume. The maximum 32 groups of 32 members fit separately from two 4,096-byte game payloads. Both lobby checks passed. |
| Bit Titans | Native game, pilot, motion, airspace and capacity checks passed. Roam tested walkable ground, jumping, landing, restart and free movement. A live game snapshot reached 4,095 bytes of the 4,096-byte public allowance. Keep group replication independent. |
| Client compatibility | Small and standard menu replays, pilot playtest and Domination controls replay passed. Twenty-three baseline frames matched exactly, including loadout editors and settings. Menu changes were reviewed separately. The Roam preview is a native capture. |
| Accounts | Both Go variants, vet, report collector and native two-room fixtures passed with simulated Discord. Tests covered 960 loadouts in the client and Go store, cancellation, shared-PC identity changes, retired pilot names, reward replay and room recovery. |
| Dangerous Cavern | Campaign networking passed. The native account drain and restart fixture passed against the canonical Windows host and client probe. The client ZIP was staged and checked locally. |
| Release preparation | Both Bit Titans install components were staged. A mismatched production fingerprint stopped packaging. The K3s base rendered locally without creating the public Service. |

The Linux Go helpers cross-compiled. This PC's Docker engine could not start
WSL2 because virtualization was unavailable. The Linux native builds, image
digest, K3s rehearsal, production setup and Windows production ZIPs remain
open. The account tests used simulated Discord. Check a real browser login,
physical controller behavior and an outside connection before public launch.
No production settings or account data belong in the source handoff.

## Outstanding work reviewed

The release includes the fixes from [#38](https://github.com/neotions/birch/pull/38)
for input release, [#39](https://github.com/neotions/birch/pull/39) for frame
bounds and [#40](https://github.com/neotions/birch/pull/40) for missing
backdrops. Their remote review status is unchanged.

The older `codex/pilot-tactics` commit `b148f68` overlaps newer pilot and
weapon work. Its separate Credits and cross-game lighting changes were left
out. The older `john-mon` and GitHub Desktop stashes were left intact.
The early shield check [#36](https://github.com/neotions/birch/pull/36)
needs review against current EMP and shield ordering. The Gauntlet record
change [#37](https://github.com/neotions/birch/pull/37), historical notes
[#41](https://github.com/neotions/birch/pull/41) and persistent lobby design
[#47](https://github.com/neotions/birch/pull/47) remain separate. Existing
engine and game backlog items were not treated as approved release features.
