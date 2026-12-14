# Birch 0.6.3 / Dangerous Cavern 0.4.1

Windows x64 playtest build. The [Knockwater Cave playtest notes](KNOCKWATER_PLAYTEST.md) describe the preceding 0.4.0 release and the remaining first-clear tuning questions.

## Multiplayer edition for itch

Use `Dangerous-Cavern-0.4.1-windows-x64-multiplayer.zip` on all PCs. This edition
supersedes the earlier guest and invite screens described below. Select
**Multiplayer**, enter a name and choose **Join with Discord**. The current
server panel reports the configured endpoint and up to five connected players.
The server remembers class and XP. A restart resets the world and unlocks.
See [the hosting guide](../games/dangerous_cavern/HOSTING.md).

The game owns Discord admission, one-time tickets, server profiles, player
limits and version 7 of the account snapshot. Birch's streaming bounds now
support ten additional observer positions. The game can request more space for
plants in separated areas when constructing the server's Brook world. Other
callers keep their default capacity. Fabric builds without a Go dependency.

Build the Windows Release targets with Go 1.24 or later installed. On the
designated server PC, use `dangerous_cavern_accounts.exe setup` beside the game
to write public settings. Preserve the private key in the host profile.
Run `scripts/package-cavern-itch.ps1 -Version 0.4.1 -BuildLabel multiplayer`
to stage a new archive. The extracted multiplayer ZIP contains 55 files.
The native restart test in `services/dcaccounts` takes an absolute
`DC_TEST_GAME` path and uses a disposable profile. It verifies the initial
class save and an exact fractional XP restore on a second host. Discord
responses in the Go tests are simulated. Live Discord approval and remote
internet play remain external checks.

## Original 0.4.1 player changes

- You can walk along the edge of a one-voxel slope and turn onto it without jumping. Two-voxel ledges still require a jump. The turns in the trail to Knockwater Cave now have more even steps. A creel that clipped the walking lane has moved aside.
- Open **Esc → Mouse sensitivity** or **Stick sensitivity**. Each has presets and a custom value from 10% to 400%. The original speed is 100%. Your choices stay on this PC.
- Enter a display name when you join or host locally. The game remembers the last name accepted by a host. A nearby teammate's name appears above their head when you have a clear view of them.
- Co-op uses the same camera smoothing as solo when you step up or down. Nearby players can hear each other's Flux, Ember and Ice wand releases. A cancelled cast stays silent.
- **Host Local** is labeled for same-PC play. Join errors now distinguish connection problems, admission failures, and a missing world snapshot. See the [hosting guide](../games/dangerous_cavern/HOSTING.md).

## Updating a party

Both players and the dedicated host use the 0.4.1 package. The game now sends committed wand releases in version 6 of its public snapshot. Finish the current campaign before switching hosts. Stopping a host ends its co-op progress. A new process creates new invites. Solo saves and the co-op name are separate.

## Implementation and verification

Birch supplies collision sweeps, contact handling, camera motion and local input preferences. A grounded flat-foot motor retries the displacement left after sliding along a riser, with the existing height, clearance and terrain readiness checks. The default Fabric capsule keeps its previous stair handling. Dangerous Cavern owns the trail, display names, visibility, audio selection and campaign data.

Build with the `windows-release` preset and use `build/windows-release/Release`. Relevant executables include `physics_tests`, `sprint_regression`, `course_tests`, `world_play_tests`, `world_menu_tests`, `player_release_tests`, `audio_tests`, `dangerous_cavern_tests` and `cavern_campaign_network_tests`.

- The original diagonal walk stopped for 116 ticks in a 158-tick probe. The durable movement fixtures use real voxel section meshes and cover shallow approaches, narrow treads and both directions along a diagonal face. They allow at most three consecutive ticks below 1 cm of forward travel after acceleration. Tests also exercise low headroom, drops, taller ledges and jumping.
- The two-client suite exercises standing, moving, reconnecting, keeping a name, seeing a teammate and hearing a committed cast once. The PCM mixer test renders each actual wand clip for a local, nearby and distant listener.
- Run `scripts/package-cavern-itch.ps1 -Version 0.4.1` after building. The local ZIP has 52 entries. Its extracted files matched the staging directory. Run `tests/cavern_campaign_bootstrap.py` with the extracted executable to check the dedicated and same-PC host paths. Use `--capture-menu join`, `--capture-menu pause` or `--capture-menu sensitivity` with `--capture FILE.bmp` for offscreen inspection.

The final Windows Release passed 58 Cavern tests, 27 campaign network tests, 9 sprint and camera tests, 12 menu tests, 18 audio tests and 62 player release tests. Physics, course, World Play, network pickup, network session, identity and presentation checks passed. The full packed motor route reached the cleared portal passage. After extraction both host paths passed the bootstrap test, including peer loss and reconnect with inventory. Offscreen captures covered the title, join form, sensitivity controls, Birch Brook and Hanging Wood.

The multiplayer verification used local sockets. A two-PC internet session on the new release and a physical controller feel check remain manual. The optional private font test requires a separately licensed font fixture.
