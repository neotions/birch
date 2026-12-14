# Dangerous Cavern 0.4.7 and Birch 0.6.7

**Field Equipment · Released on Windows December 13, 2026 · Linux candidate in qualification**

[Windows build 2693993 on itch](https://neotions.itch.io/dangerous-cavern) · [Deployment record and checksum](DANGEROUS_CAVERNS_DEPLOYMENT.md) · [Linux server setup](../games/dangerous_cavern/HOSTING_LINUX.md)

**Knockwater login fix.** Build 2693993 lets a verified returning character enter Knockwater directly from the multiplayer menu. If the hunt has reset and the saved spot is behind a closed crossing, the character arrives at the nearest accessible checkpoint. The Windows server stays on 0.4.7.

### Windows verification

- 125/125 CTest checks passed in the final combined run. These covered 121 Cavern gameplay and presentation cases, three native network suites and the campaign bootstrap. The packed motor walked the full route, escaped the Fishery, Tarn and Cathedral water edges and traversed the cleared portal passage.
- 37 standalone campaign network tests passed. The 38th case runs under the Go service fixture, where it passed on a fresh connection and after restart. Five-player admission, private item access, equipment replication, snapshot capacity and a trout trade followed by reconnect were exercised using local test accounts.
- Windows engine, physics, streaming, camera, binding, diagnostic terminal and Fabric checks passed. Go vet and the Windows account and report suites passed. Two new Vulkan captures use the offscreen arguments `--cavern-preview mana-totem` and `--cavern-preview ember-burst` with `--audio-off --frames 30 --capture FILE.bmp`.
- The downloaded Windows client matched all 73 staged files. The old client received the version warning after cutover. Native loopback and service probes used synthetic identities. Real Discord login with the private item, manual controller feel and a remote friend session remain playtest checks.

**Keep the live game on the current Windows PC.** Keep building the Windows client and host together and publishing the client through Butler as usual. Add a separately tested Linux server artifact to that workflow. The move to a new machine comes later.

For full qualification, run an isolated copy of the matching Windows itch client alongside the live server. Sign in with Discord against the Linux test endpoint, fish in the Brook and enter Knockwater. After a restart, the same character should return to the saved spot or nearest reachable checkpoint. The Windows production server stays available throughout.

The previous Windows release was [DC 0.4.6.3 and Birch 0.6.6](DANGEROUS_CAVERN_0_4_6_RELEASE.md). Ship the Windows client and host together after their checks. Linux qualification runs separately. Production remains on Windows.

## Release scope

| Owner | First deliverable | Proof |
| --- | --- | --- |
| Birch 0.6.7 | Portable native TCP transport, bounded session retention and a headless build path | Run the same protocol and simulation tests on Windows and Linux without a graphics device on the server |
| Dangerous Cavern 0.4.7 | Native Linux campaign host, Go account service and portable save verification | Windows clients complete a real Discord join against isolated Linux and retain progress through a restart |
| Release tooling | Existing Windows client and host plus a private Linux test bundle | Compare versions and content hashes, run the extracted Linux bundle, test the same Windows client against both hosts |

The reference test target is Ubuntu 24.04 x86-64. It matches the existing [Linux GCC 13 CI environment](../.github/workflows/ci.yml) and leaves the new machine and service manager open. The Windows host remains the production target. Linux desktop play is outside this release.

## What players experience

- Keep the current Multiplayer button, character names, Discord sign-in, five slots, wrong-version warning and feedback form. Friends need no port forwarding, service install or invitation. Preserve existing control bindings when adding the class equipment action.
- Keep one authoritative Brook and Knockwater campaign. A player on the dock and a player in the cave must both be able to play at the same time. Preserve the 15-second reconnect grace, ticket validation and locked Hart entrants.
- Preserve each Discord character's class, fractional XP, purse, weapons, quest rewards, timed supper expiry, skills, hotbar, arrival history, logout pose and Brook return pose. Keep solo saves on the player's PC. Honor existing fallback rules for a closed passage or locked arena.
- A planned restart still ends the hunt, temporary inventory and chest claims. Say so before maintenance. An empty server should stay available. Do not change time progression or automatically reset the hunt when the last player leaves in this port.

## Gameplay

### E · class equipment

**E is the class equipment key for 0.4.7.** Each class has a confirmed item. The existing R abilities stay in place, and all three classes can still use ordinary gear freely.

| Class | E · Class equipment | R · Class ability |
| --- | --- | --- |
| Ranger | Link Bomb | Bullseye |
| Warrior | Stun Bomb | Keen Strike |
| Mage | Mana Bomb | Flux Ward |

**Ranger.** The Link Bomb is a round midnight-blue voxel bomb with a brass cap and a golden spark. It bursts immediately on impact and deals 30 damage within 3 metres. It recharges in 12 seconds.

**Mage.** Mana Bomb plants a luminous totem in a dotted circle of radius 3 metres. It pulses 8 magic damage per second for five seconds, with a 16-second cooldown.

**Warrior.** Stun Bomb stops ordinary enemies in a 3.5 metre radius for two seconds. Old Knock and the Hollow Hart ignore the stun. Recharge takes 14 seconds.

**Unlock and aim.** At combat level 5 the class item becomes available automatically, including on returning characters. Tap E to cast, hold to preview the landing circle within 15 metres, release to cast or right-click to cancel. The Bag describes the item. It consumes no hotbar slot.

**Controls.** Equipment is rebindable in [Controls](../games/dangerous_cavern/controls.hpp). Legacy saves retain all 13 actions. If E is occupied the game picks an unused key and displays the binding. The controller uses the left bumper. Cancel with right-click or the east face button. The host validates class, level, aim and cooldown. R stays independent.

### Three skills, one bag

Keep **Fishing, Woodcutting and Cooking** as the only skills. Set aside all other trades for now. Keep the forge, apothecary and farm as parts of Birch Brook without adding progression, locked skill tiles or coming-soon prompts.

**Catch a Silverfin, press B and see Silverfin ×1 beside your other items.** A second catch updates that stack to ×2. Give every product its own icon, name, quantity and item details in the main Bag. Keep the ten hotbar bindings independent of bag capacity. The Skills page shows levels, XP, best catches and the cork float upgrade.

| Skill | Main Bag items | What the player can do |
| --- | --- | --- |
| Fishing | Brook trout, Silverfin, Deep char | See the species named in the catch message. Collect basket trout into the same Brook trout stack. Choose which fish to cook. |
| Woodcutting | Cut timber, Kindling, Straight stock | Split timber, fuel the smoker or trade straight stock for the float. Show the relevant station in the item details. |
| Cooking | Pan fish, Smoked fish | See healing before eating. Cook or smoke using the selected ingredients, then eat the resulting food directly from the Bag. |

**Migration.** In 0.4.6.3 species were used for records, then the catch became a generic Fresh fish counter. That counter was temporary. The new [Brook inventory](../games/dangerous_cavern/brook_supplies.hpp) stores each species in its own live stack. Earlier skill levels and records stay on the same character.

**Ownership.** The Bag, cooking, eating, discards and serving counter all read the same live item quantities. Birch validates the full set of changes before consuming ingredients. A player's eight counts travel in a private campaign snapshot. Rejoining during the same host session restores the stacks. Starting a new run leaves previously saved skill levels and records intact.

**Acceptance check.** In solo and multiplayer, land two Silverfin and one trout. Open B without switching tabs. Cook one Silverfin and verify one Silverfin, one trout and the awarded portions remain. Eat a portion, split timber, smoke a fish and share an item with a friend who has none. Check counts on both ends, after cave travel and after reconnecting. A full stack or rejected action must never lose ingredients, duplicate a catch or show a false success.

### Climbing out of water

Swim into a low bank to climb out. Hold Jump / rise (Space or the controller south button by default) for higher docks. The motor checks for a walkable lip, room for the body and loaded terrain. It measures the lip from the waterline because even at full ascent the swimmer's feet rest about 84 cm below the surface. Allow roughly one voxel above the water automatically and two with rise held. The same motor handles solo play, client prediction and the host.

The packed [Knockwater tests](../tests/cavern_layout_tests.cpp) reproduced the original stall on the Fishery planks, the Tarn ford and the Cathedral return stair. All three now pass for solo and actor movement. The far wall still requires the bridge. Also covered are the [Brook dock](../tests/cavern_landing_tests.cpp), [blocked headroom and unloaded terrain](../tests/physics_tests.cpp) and [logging back in while swimming in the Swallow](../tests/cavern_campaign_network_tests.cpp) on Windows loopback. Repeat the swim and reconnect on the Linux host during qualification.

**Windows Release check, December 12.** The client and host built in the canonical checkout. All 112 game tests, 35 campaign networking tests and 22 selected engine and Fabric checks passed, including the full packed route to the portal. This covers the water fix. See the December 13 results above for the coordinated build.

### Subtle walking bob

Give each footfall a barely perceptible vertical rise and settle. Start around 4 mm at walking pace, one third of the existing sprint amplitude in [WorldCameraMotion](../engine/include/birch/world_camera_motion.hpp). Pace it by distance actually walked. Blend into sprint and ease back to stillness while stopping or aiming. Keep the horizon level, with no sideways sway or change to aim. Leave swimming, falling and cutscenes alone.

Check a long Brook walk, stopping against a wall and a narrow ledge in Knockwater. Compare solo and multiplayer through movement corrections. The player should feel the steps without having to fight the camera to read a sign or track a target.

### Magic Wand · private multiplayer item

*“Mind where you point that. You're going with it.”*

- **Look.** An emissive crown waves through pink, gold, lime, mint, blue and violet. The bolt trails colour and scatters coloured sparks on contact. The held wand uses a single soft light.
- **Teleport.** Fire one rainbow missile per click. The instant it lands, teleport the caster to the impact point, keeping their view direction. This is the wand's only action. It deals no damage.
- **Landing.** Place the caster's feet at the hit point on walkable ground. For a wall or obstruction, use the closest clear foothold immediately beside the impact on the side the missile struck. If there is no safe space or the missile expires without a hit, leave the caster where they are. In multiplayer the host resolves the hit and moves only the caster.
- **Access.** Use the existing [developer item system](../games/dangerous_cavern/dungeon_items.hpp) for a separate `cavern:magic_wand`. In multiplayer, only the host can grant it to the owner's verified account. Recheck permission on use and reconnect. Keep it out of loot, shops, trades and permanent gear saves. No nickname, public client flag or copied hotbar slot can grant it.
- **Additional playtest checks.** Test a distant ledge, wall, low ceiling and miss. Watch from a second client and confirm one teleport on impact, no damage and no movement of bystanders. Check the glow in sunlight and deep darkness. Try a normal account and reconnect after removing access. Verify that the regular and Ice wands still work as before.

### Ember Wand · Dungeon Test only

**One second after the bolt lands, the ember explodes for 10 area damage.** Keep this separate from the developer Magic Wand. Leave the Ember Wand's availability unchanged for now.

| Moment | What the player sees |
| --- | --- |
| Contact | Keep the familiar [wand impact](../games/dangerous_cavern/wand_impact_visual.hpp). As the little cubes scatter, one bright coal stays exactly where the bolt landed, even if the target moves away. |
| During the second | The coal swells, shrinks and pulses faster. A few sparks draw inward. Its orange centre turns almost white just before it pops. |
| At 1.00 s | Take the timing and shapes from [BitTitan's eruption](../games/bittitan/visuals.cpp). Two overlapping white-hot blocks expand into a squat, uneven fireball. Orange fragments fan out, arc down and shrink. A soft amber halo briefly lights the nearby rock. |
| Afterward | The glow dies first. The last few red flecks fall and disappear. Leave the terrain intact. |

**Dungeon Test.** Keep direct damage. Each confirmed enemy or solid surface contact starts one fuse at the impact location. At tick 120 apply 10 damage once per exposed enemy within 2.5 m. Misses, expiry and stream stalls leave no ember. The effect uses the same line-of-sight and single-target filtering as class equipment. Regular campaigns keep their original loot tables.

Test a wall hit, a moving target escaping the radius, another stepping in, an enemy behind cover and two overlapping casts. Verify no early damage at tick 119, one burst per cast at tick 120 and no duplicate damage after reconnect.

## Hosting and verification

```text
Windows game → local Go helper → isolated test endpoint TCP 38120
                                     │
                         Linux Go account service
                         ├── Discord, status, feedback
                         ├── private key and character files
                         ├── stdin/stdout for tickets and saves
                         └── loopback TCP for game traffic
                                     │
                         Linux native C++ campaign host
                         └── Birch Brook + Knockwater Cave
```

The native process already owns physics, gameplay and both worlds. Keep Go responsible for sign-in, the public connection and storage. Keep one native simulation and one wire format across platforms. A second simulation in Go or a Windows compatibility layer would introduce a second deployment and verification path.

### Two independent environments

| | Windows production | Linux qualification |
| --- | --- | --- |
| Routing | Existing `dangerous-cavern.squadserver.net:38120` | Separate test address, isolated network or VM. No public DNS change |
| Identity and storage | Existing key, account files, feedback and live party | New disposable test key, empty private directory and synthetic migration fixtures. Never copy the live signing key into CI |
| Client | Normal itch install and public settings | Same versioned game and helper binaries in a separate extracted directory. Supply only the test address and test key fingerprint through its own `multiplayer.json` |
| Updates | Current [Windows deployment procedure](DANGEROUS_CAVERNS_DEPLOYMENT.md) | Build an archive, boot from extraction, test, retain checksums and logs. No automated production deployment |

The game version must match the helper and server. During development, use a matched candidate of the existing Windows client built in the canonical Release directory. A 0.4.6.3 client should reject a 0.4.7 server. Never weaken the version check to run a test. After the ordinary Windows release, repeat the check with an isolated copy of the fetched itch client.

### Design review of the 0.4.6.3 baseline

These are the conditions that prompted the port. The implementation now uses [shared native build targets](../cmake/NativeCampaign.cmake) and a separate [headless workflow](../.github/workflows/cavern-dedicated.yml).

| Finding in 0.4.6.3 | Consequence |
| --- | --- |
| [Build targets](../CMakeLists.txt) place the campaign host, client transport library and account binary under `WIN32`. The pack targets derive paths from the graphical game. [Dependencies](../cmake/Dependencies.cmake) configure SDL even for a native server build. | Existing Linux engine CI cannot certify this server. Separate common dependencies, pack staging and server tests from the desktop targets. |
| [TCP declarations](../engine/include/birch/net_loopback.hpp) and [implementations](../engine/src/net_loopback.cpp) are behind `_WIN32`. The scheduler, framing and [tick pacer](../engine/src/net_tick_pacer.cpp) already have portable code. | Isolate the OS calls and retain one framing, admission and replication implementation. |
| [Campaign entry](../games/dangerous_cavern/campaign_main.cpp) uses module handles, Windows pipe reads and writes. [Go host](../services/dcaccounts/host.go) always looks for an executable ending in `.exe`. | A Go cross-build alone cannot run the campaign. Port child discovery, private pipe I/O and lifecycle together. |
| [Endpoint selection](../services/dcaccounts/server_config.go) resolves to loopback if the local private key matches. | The former Windows host can keep dialing itself after a DNS change. Test that PC explicitly. |
| [Account admission](../games/dangerous_cavern/campaign_host.cpp) caps issuance at 4,096 tickets per process and 32 outstanding. [SessionScheduler](../engine/src/net_session.cpp) retains spent invitations and detached session entries. | An otherwise healthy server eventually refuses new joins. Reclaim retired state before lifting the lifetime cap. |
| [Profile writes](../services/dcaccounts/profiles.go) sync a staging file then rename it. [Main](../services/dcaccounts/main.go) currently subscribes to interrupt. | Prove durable writes and graceful service stops on Linux. Include failure cases during the replacement of a save. |

### Linux results on December 13, 2026

The 0.4.7 x86-64 candidate was cross-compiled with Zig/Clang and Go from the current Windows checkout. The private archive includes the two approved Windows world packs. The extracted package started on Ubuntu 24.04.5 x86-64 under QEMU software emulation. No production data or signing key was used.

- Both executables reported 0.4.7. The archive checksum and dynamic library checks passed.
- Both service starts reported the correct TLS status and excluded a second writer. Both drained on SIGTERM.
- Five transport tests passed, covering 4,100 admissions and stale proofs. The native client fixture passed both fresh and restored profile cases across a connected shutdown.
- The canonical Windows native test client joined the Linux process through a localhost-only tunnel. With a synthetic verified account, the test received a snapshot, changed facing and checked the saved pose, XP and purse at shutdown. Fourteen Linux campaign tests passed, including cold cave login and strict wire validation, five concurrent accounts and refusal of a sixth. This test bypasses live Discord and the public internet.
- The [operator guide](../games/dangerous_cavern/HOSTING_LINUX.md) covers setup. A native GCC 13 CI run, sanitizers, a real Discord play session and the five-player soak remain separate qualification gates. Emulated timings are unsuitable for capacity planning.

## Qualification checklist

### 1. Birch transport and server build

- Keep the `SessionLoopbackServer` and `SessionLoopbackClient` caller contracts. Put handles, close, nonblocking setup, readiness, connect completion, socket errors and partial reads/writes behind small private platform functions. Reuse the Windows behavior for numeric IPv4, backpressure, peer filtering, timeouts, disconnects, stale input rejection and resume. A peer closing during a write must never terminate the process.
- Add an opt-in server build that configures without SDL, Vulkan, shader tools, audio devices, a desktop or Fabric assets. Keep native C++20, Jolt, content dependencies and threads. Preserve the existing full build, Fabric entry point, Windows launcher and canonical Windows Release directory. Run Linux builds on a Linux runner from the same source revision.
- Build the transport client library on Linux for tests. Keep the Windows resources, graphical client, Discord desktop integration and Windows diagnostic harness separate. Move the existing pack output paths off the client executable. Stage the exact same approved pack bytes for both products. Verify the host reads them before considering independent generation.
- Reclaim expired or consumed invites and detached sessions after final ownership cleanup. Preserve pending receipts, controller generations and live reconnect proofs. Keep bounded rejection history where existing callers distinguish expiry from an invalid proof. Prove that late packets cannot attach to another actor. Keep the concurrent caps. Run more than 4,096 issue/expire/join/disconnect cycles, including unredeemed tickets, and prove the next legitimate login succeeds with bounded storage.

**Exit test.** A native Linux host starts from an unrelated working directory with no display, loads both packs, accepts a private test client, simulates movement and combat, transfers worlds, resumes and exits cleanly. Repeat transport tests on Windows. Keep the same 120 Hz simulation and 4,096-byte snapshot limit.

### 2. Dangerous Cavern server on Linux

- Resolve the sibling native host by platform and check its version before accepting joins. Keep the public account service on TCP 38120. Bind the native account-mode socket to loopback on an automatically assigned port. Keep the local browser callback on the player's PC. Do not publish a second game port.
- Keep the bounded [account pipe](../services/dcaccounts/campaign.go) with its 512-character records, one outstanding request, `READY`, `ONLINE`, `TICKET`, `SAVE` and compatible restore generations. Separate protocol output from logs. Test fragmented lines, slow or missing readers, parent exit and child failure. Neither a stalled save nor an interrupted pipe should leave a healthy-looking lobby over a dead campaign.
- Start with one foreground command. Run the Go parent from the extracted directory with `server --config … --profile-dir …`. It owns one native child. Ensure startup with explicit paths works without a desktop user profile. Run as an unprivileged account. Keep saves, the signing key, feedback and backups outside release directories. A machine-specific installer can follow once the target is known.
- Handle interrupt and SIGTERM. On a planned stop, close admission, finish the current simulation tick, force one final pose and progression write for every connected character, drain the pipe, sync saves, reap the child and exit. Report incomplete shutdown if the deadline expires. Go's default [CommandContext cancellation](https://pkg.go.dev/os/exec#CommandContext) can kill the child immediately. Give draining its own lifetime.
- Keep DCP5 and both rotating generations. Reject a second writer for the same state directory. On Linux, sync the containing directory after publishing the replacement, as described by [fsync(2)](https://man7.org/linux/man-pages/man2/fsync.2.html). Validate interrupted saves, a full disk, bad permissions, corrupt data and a missing or mismatched key. A failed migration must never silently create empty characters or a new server identity.
- Add a private operator status summary for build, readiness, occupancy, last activity, save failures, restarts and tick timings. Keep prior-hour activity available through restarts so the operator can check for recent visitors. Never place raw identities, tickets, OAuth tokens or feedback bodies in routine logs or public status. Retain menu feedback in the existing inbox. Update the separate [crash report schema](../services/dcreports/main.go) for the new version pair without turning it into a required game service.

**Exit test.** With temporary credentials and synthetic accounts, stop the service immediately after a purchase and a turn with no XP change. After restart, verify the debit, pose, profile and existing session-reset rules. Kill each process independently, then prove recovery leaves one writer, one listener and one campaign. Check that broken configuration reports a useful error without an endless restart loop.

### 3. Play and operations gates

| Test | Required result |
| --- | --- |
| Clean Linux build and extracted package | Build on Ubuntu x86-64 using Release and a separate sanitizer CI job. Run without the source tree, a GPU or a desktop. Verify version, pack hashes, Lua content and readiness. Reject the wrong pack or helper version. |
| Windows to Linux | Exercise a real Discord join from a separate Windows test install and a second Windows player. Confirm that the test fingerprint keeps the operator's PC on the test endpoint while its ordinary install still sees production. Check a stale client before OAuth, five simultaneous players and refusal of a sixth. Confirm feedback works without consuming a slot. |
| Actual play | Fish, cut wood, cook, open a cache, spend coins, cross into Knockwater, fight and return. Split players across both worlds. Confirm a shared encounter, loot isolation, combat XP, death, Hart entry and reconnect behavior. |
| Saves and recovery | Test old and current profiles, exact facing and position, disconnected actors, locked arena fallback, restart with players online, no double claims on reconnect and restoration from a private backup. |
| Long runs | Compare Windows and Linux on a matched five-player route. Record cold start, CPU, memory, tick p50/p95/p99/max, stalls, queue depth and save latency. Use 8.33 ms as the 120 Hz tick budget. Run a 24-hour idle/active soak plus accelerated churn. Investigate accumulating tick debt, unbounded memory or failed joins before promotion. Recommend host sizing only after measurements. |

Run existing campaign, movement, streaming and save regressions alongside the new cases. Extend [native profile restart tests](../services/dcaccounts/campaign_test.go) with a headless protocol fixture. Keep [Windows bootstrap coverage](../tests/cavern_campaign_bootstrap.py) for the actual client and add a Windows-to-Linux integration job. A successful Linux build or an ONLINE probe alone does not pass the play gate.

### 4. Package and hand off the Linux build

Produce a private `Dangerous-Cavern-0.4.7-linux-x86_64-server.tar.gz` with the Go parent, native host, both world packs, `engine/assets/world_items.lua`, required runtime files, licenses, sample configuration and start/stop instructions. Record commit, versions, SHA-256 hashes and pack revisions. Keep Brook 14 and Knockwater 6 unless a game change requires another bake. Include a clean-machine test transcript, measured resource use and a list of remaining machine-specific decisions.

Run the Linux build and extracted-package smoke test on a Linux runner. Repeat from an unrelated working directory with no compiler, Go toolchain or graphics stack installed on the runtime image. Generate a synthetic Windows DCP5 profile with a test identity, transfer it to the Linux fixture, change it with the Linux host, and verify Windows can read it back. Test a prior save generation as well. Run the current Windows regression and packaging workflow independently. The Linux package stays out of the Windows itch channel.

**Production remains on Windows.** Linux qualification includes a native start, Windows gameplay, a real Discord sign-in on an isolated server, restart checks and sustained load. Record each result separately. Leave production DNS and routing in place.

## Later migration checklist · outside 0.4.7

1. Select the machine using measured requirements. Choose how to supervise the Go parent. With systemd, test [KillMode=mixed](https://www.freedesktop.org/software/systemd/man/latest/systemd.kill.html) so the parent receives the first stop request and remains alive until its child finishes.
2. Rehearse installation, stop, restart, staged Windows join and rollback with an isolated identity. Check the intended Linux machine, persistent storage, network route and ownership of DNS before scheduling the live change.
3. Before promotion, confirm the maintenance window, current players and recent activity. Stop the Windows writer, take a verified private backup of the full Server directory, and transfer it privately with the same key and account namespace. Verify both save generations, key fingerprint, feedback inbox and profile count. Take the old active directory out of the Windows helper's discovery path while retaining a protected rollback copy.
4. Start Linux privately with the same version already on itch. Confirm the matching versions, content hashes and both loaded worlds. Preserve the public hostname and port. Move the existing endpoint to Linux, verify it from outside and test from the former host PC. A same-version machine move should require no new client release.
5. If cutover fails, stop Linux first. Preserve any newer account data, verify compatibility and move the latest valid state back before bringing up one Windows writer. Restore routing and the matching client build together. Never replay an older backup over newer progress without reconciliation.

## Open decisions

- Confirm the Linux host, CPU architecture, service manager and where its persistent storage lives.
- Decide whether the operator needs a container package in addition to the native service. Keep both processes together if containerized so their private pipes and loopback connection stay local.
