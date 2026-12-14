# Dangerous Cavern 0.4.6.3 · Birch Brook

Birch 0.6.6, Windows x64, Brook recipe 14 and Knockwater recipe 6. The [design study](DANGEROUS_CAVERN_BIRCH_BROOK_SKILLING.md) records the visual target and the original research. The [player guide](../games/dangerous_cavern/README.md) covers the playable rules.

## Lanterns and saved locations in 0.4.6.3

Birch Brook has 64 lanterns at the Hearth, homes, bridges, mill, dock, stairs and workstations. Nearby streets and distant landmarks share eight local light slots with held equipment and spells. The lamps stay lit during the day. The terrain recipes and the darkness outside town are unchanged.

Solo Play stores feet, facing, world, checkpoint and the Brook return pose in `location.sqlite3` on normal exit. The game requests a second streaming observer for cold arrivals. Birch checks collision before moving the player and keeps the spawn available if the destination fails. Preview modes and Dungeon Test leave the location alone.

Discord characters use the same crossing rules. The native host sends positions to the account service on disconnect, world changes, progress changes and at five-second intervals when moving. The service reads DCP1 through DCP5 and writes DCP5. Older characters begin at the Hearth until they have a saved position. An ordinary reset keeps the saved spot on the accessible side of each barrier. A closed passage or a locked fight sends the player to a reachable checkpoint. Completed solo characters retain the Upfall return passage. These checks do not resume an encounter or reopen a gate.

The multiplayer menu checks the client, local helper and configured server versions. A mismatch blocks Join before Discord authorization. The server checks again on admission. Earlier clients lack the new warning and may report a generic failure until updated.

### Windows verification on December 12, 2026

The canonical x64 Release build passed 110 gameplay tests, 35 campaign network tests, 14 menu tests and six CTest entries covering world play, Discord identity, diagnostics, campaign bootstrap and both Fabric checks. Both Go services passed their test suites and vet. A temporary account survived a real native host restart with fractional XP, equipment, position and facing. A second test joined a cold cave, saved a turn on disconnect, handled a blocked route and exited to the saved Brook location. Solo checks covered transactional saves, stale writes, packed collision and travel. No external friend or live Discord OAuth round trip was used.

Matched Vulkan captures showed the riverside lane changing from mean luma 7.9 to 55.9 out of 255. Landing luma went from 13.7 to 30.6 at night and from 95.2 to 100.7 by day. Local captures and logs are under `artifacts/dc0463`. [Deployment records](DANGEROUS_CAVERNS_DEPLOYMENT.md) cover Windows build 2690827 and the matching service restart.

## Loading screen fix in 0.4.6.2

Multiplayer loading cards now show Birch Brook or Knockwater Cave, matching solo. The native font drew an unsupported bullet as a question mark in the campaign title. The HUD and window now use a plain hyphen and retain the version. Both world packs and the multiplayer protocol are unchanged.

The published Windows build 2690589 matched all 73 staged files. Both destination cards and the title were captured from the download. The focused checks under `artifacts/dc0462` passed, including nine Cavern tests, 34 campaign tests, 14 menu tests, the account and reports suites, Discord identity, diagnostics and both Fabric checks. This patch used targeted testing. The full traversal results below are from 0.4.6.1.

## The hillside update

Follow the steps past the well to Larkspur Cottage or take the lane between the mill and carpenter to Orchard House. The taller banks, terraced gardens, porch lights and paths change both collision and the village skyline. The opening now fades in the town name and looks through the birches at the upper cottage between shots of the waterwheel and dock. The saved first-arrival flag is preserved.

On Windows, **Feedback** sends a suggestion or bug report to the running host. The [hosting guide](../games/dangerous_cavern/HOSTING.md) explains how to read and archive the private inbox. Failed submissions retain the draft for this session. **Discord activity** is a separate, opt-in preference. It shows the current activity, class, level, session time, a link to the game and, in co-op, the number of players connected in the same area. It uses [Discord desktop IPC](https://docs.discord.com/developers/topics/rpc) with no additional login scopes. The game supplies preset text, never player names, server endpoints, account identifiers or feedback.

## The waterfront

From the starting house, go down to the fishing hut. The timber shed is across the footbridge. Look up from the landing to see the bridge above the wheel. Walk under the inn to the wheelhouse or take the stairs to Mara's cookhouse. The forge, apothecary and farmhouse occupy the high ground. Their trades are reserved for later.

The new waterfront sits beside the existing starting house. It preserves the hike to Knockwater, the optional Old Cut route, the provisioner and the cave progression. Pixel and Echo use the shared cat models. The cats, work sites, wheel, hoist, residents and lamps are game content.

## Rules and saves

Fishing, Woodcutting and Cooking have separate ten-level progressions. The bait basket and smoking rack are single batches. Time advances with simulation. No offline production or coin reward is attached. The serving counter supports a one-item offer and acceptance in multiplayer. Changing weapons, walking out of range or losing focus can interrupt work.

The solo rewards record and Discord character carry skill XP, best fish sizes, the cork float and arrival history. Session supplies stay separate from those records. The original 0.4.6 service introduced DCP4. Version 0.4.6.3 adds the location fields in DCP5. The campaign uses public view 12/13, owner view 9 and intent 4. Upgrade the host and client together.

## Engine and game boundary

Birch exposes liquid surface queries, camera sequences and action bindings. Dangerous Cavern owns the catch rules, tools, materials, key defaults, NPCs, cinematography and shot triggers. The first arrival, timber crossing and Hollow Hart introduction use the live world. Entrants can skip the Hart scene individually. The host waits for every entrant to skip or for the reveal timer to expire before attacks start.

The pause menu includes keyboard controls. Action prompts reflect the selected bindings. The held wand has a revised collar join. Keen Strike adds a corona to the blade.

## Reproducing a screenshot

From the repository root in PowerShell, use a frame-limited capture with a preview location. The camera arguments are eye XYZ, target XYZ and vertical field of view. The capture uses the actual world and omits the HUD and foreground equipment.

```powershell
$game = "build/windows-release/Release/dangerous_cavern.exe"
& $game --audio-off --frames 100 --capture brook.bmp --cavern-preview landing --still --still-camera 421.1 50.75 286.8 432 42.5 305 63
& $game --audio-off --frames 100 --capture dusk.bmp --cavern-preview landing --still --still-hour 18 --still-camera 431 39 294.7 429 40.8 310 72
& $game --audio-off --frames 100 --capture hart.bmp --cavern-preview tarn --still --still-camera 392 36.64 247 400 38.7 245 52
```

## Windows verification for 0.4.6.1

The December 12 checks under `artifacts/brook-hill` used the canonical Windows Release build.

| Check | Result | Evidence |
| --- | --- | --- |
| Game | 101 passed including both stepped approaches, the second camera glide, draft handling, public activity labels and packed traversal | `town-final.log`, `dungeon-final.log`, `loot-final.log` |
| Multiplayer | 34 passed, including five players, travel and rejecting an older baseline | `net-final.log` |
| Services | 36 account and 3 report tests passed. Go vet passed. The packaged helper saved both categories to an isolated inbox, used no game slot and detected a stopped server | `dcaccounts.log`, `dcreports.log`, local loopback check |
| Presentation | All three arrival previews, title menu and feedback form captured in Vulkan. 14 menu, 3 Discord identity and 64 player checks passed. The optional licensed-font test skipped | `intro-*.png`, `title.png`, `feedback.png`, `player.log` |
| Compatibility | Diagnostics, Fabric validation and headless Fabric passed | `checks.log` |

Discord RPC testing used a simulated desktop client and a native Windows pipe. Profile rendering on a live Discord account and a remote friend's join remain manual checks. The seven hillside and waterfront stills are in `artifacts/itch/Dangerous-Cavern-0.4.6.1-stills.zip`.

To preview the new camera without changing an existing character, run the following command from the release folder. Substitute `arrival-wheel` or `arrival-dock` for the other two shots.

```powershell
.\dangerous_cavern.exe --audio-off --frames 180 --cavern-preview arrival-hill --capture intro.bmp
```

## Previous Windows verification for 0.4.6

The [deployment guide](DANGEROUS_CAVERNS_DEPLOYMENT.md) records the published client and server checks. Local evidence for December 12, 2026 is under `artifacts/dc046`.

| Check | Result | Evidence |
| --- | --- | --- |
| Solo and world suites | 93 passed, then one additional test exercised all ten work sites through the interaction ray from solid ground | `final-solo.log`, `props.log` |
| Campaign | 34 passed including five-player admission, snapshot size and loopback travel | `final-net.log` |
| Controls and presentation | 14 menu tests and 64 player release tests passed. One licensed-font test skipped | `world_menu_tests.log`, `player-final.log` |
| Other checks | Column runtime, Go accounts and reports, diagnostics, Fabric validation and headless Fabric passed | `fabric.log`, `diagnostic.log` and native test commands |
| Vulkan trail walk | 29,063 ready frames. Median 0.847 ms, p95 1.257 ms, peak detail terrain 274,932,840 bytes. Zero collision stalls, pressure evictions or pressure deferrals | `final.csv`, `trail-final.log` |

The trail walk was an uncapped offscreen run. These are observed frame times on one PC. There was no matched prior-version benchmark, Metal run, remote Discord play session or human first-clear timing pass. The gallery contains 12 unretouched 2560 × 1440 PNG captures. Publishing a build through Butler leaves the page gallery unchanged.

## Playtest questions

Check whether new players can land a fish without directions in 90 seconds. Watch for false bites near ledges, the time needed to understand the splitting block and any frustration at full stacks. Test several real anglers at once with a reconnect. Listen for bite cues over the wheel. Verify prompts with a physical controller. Mouse buttons are the supported controls for active skilling in this build.
