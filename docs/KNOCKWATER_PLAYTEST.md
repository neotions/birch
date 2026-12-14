# Knockwater Cave · Windows playtest 0.4.0

The Windows x64 candidate runs on Birch 0.6.2. The [game guide](../games/dangerous_cavern/README.md) covers the route, controls and saves. Use [Play with a friend](../games/dangerous_cavern/HOSTING.md) for direct hosting. The [design study](DANGEROUS_CAVERN_KNOCKWATER_CAVE.html) records the original visual and pacing targets. Its paintings are concept art.

## What ships

The campaign mounts the new 432-column Knockwater pack at the existing dungeon pack path. The route drops 142 m from the Swallow to the Upfall. The Fishery is optional. A full clear of the main dens has a budget of 1,499 damage XP. Killing Old Knock adds 420. Actual XP depends on participation, enemies bypassed and repeated attempts. Level 7–8 is a recommendation. The Hart chooses 780 or 1,180 health when the attempt starts. A fallen entrant still qualifies if the party wins.

Solo Play persists the finished hunt, portal passage and Ice Wand claim as one versioned fact alongside the existing class and XP records. Dungeon Test and finite captures cannot grant a solo completion. Co-op progress belongs to the running host. The portal shows the future depths. It has no generated destination in this build.

## Ownership

- Dangerous Cavern owns the terrain recipe, map tiers, creature roster, combat decisions, scenery, opening conditions, retry rules, shared XP, rewards and host configuration. Both modes run the same expedition runtime. Co-op projects state through the campaign wire to the shared renderer.
- Birch supplies reusable actor breath, relocation, empty carriers, projectile retirement, navigation source switching, IPv4 transport and random invitation tokens. The default Host Local launch still uses loopback. The dedicated executable opts into other interfaces explicitly.
- The itch component installs both executables and only the two Cavern packs. It includes shared sound and texture dependencies, the firewall guide, notices and the itch launch manifest. The checkout's developer executables and personal fonts stay outside the ZIP.

## Evidence from 11 December 2026

Built in the existing checkout on `birch-0.6-netcode` using `cmake --build --preset windows-release`. Run these checks from the repository root with the listed Release targets built.

```powershell
$r = 'build/windows-release/Release'
& "$r/dangerous_cavern_tests.exe"
& "$r/cavern_campaign_network_tests.exe"
& "$r/world_play_tests.exe"
& "$r/player_release_tests.exe"
& "$r/net_loopback_harness.exe"
python scripts/check_cavern_presentation.py
python tests/cavern_campaign_bootstrap.py "$r/dangerous_cavern.exe"
```

- The 54 game tests passed. The streamed motor test walks the route with panel edits and an explicit transfer to the arena. Separate fixtures test actual interaction, cage travel, live combat, party credit, retry, victory and the reopened passage. The wet-trail fixture uses a direct damage event to finish the boss. These tests cannot establish a human clear time.
- The 19 campaign tests passed. The two-socket route enters the cave, fights there and checks travel. The loopback harness passed seven scenarios. World play, terrain views, streamed terrain edits, hit queries, save slots, world transfers and network package B also passed. Player Release passed 61 tests with one optional licensed-font check skipped. The shared-presentation check passed and still lists nine differences between modes.
- Ran `scripts/package-cavern-itch.ps1 -Version 0.4.0` after the Release link. The ZIP contained 52 entries. File hashes matched after extraction. The extracted title, town and authored cave previews ran offscreen on Vulkan. The separate screenshot gallery uses the extracted game and its preview kit.
- Ran the bootstrap script against the extracted executable from another directory. The two dedicated-host clients joined through an explicit IPv4 address on this computer. The test checked address filtering, new invites, peer loss, movement, reconnect, inventory retention and profile isolation. No external router, public connection or encrypted transport was tested.

## Next session with a friend

Time from taking control in the cave to defeating the Hart. Record the class, level on entering Hanging Wood, level at the Tarn, Fishery choice, deaths, and time from each wipe to regaining control. Keep successful active time separate from total elapsed time. Try one run with a partner waiting at the tracks, one solo pull, and a shared pull where a participant falls before the last phase. Check the bell, the shortcut and both rewards afterwards.

The first-clear goal is 18–22 minutes. The difficulty target calls for most inexperienced characters below level 5 to lose fairly, with a skilled early win possible. Those targets, real internet play and live frame pacing still require play sessions.
