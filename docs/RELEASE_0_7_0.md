# Birch 0.7.0 Windows candidate

**14 December 2026 · local Windows x64 builds · source based on `7617690` with working changes**

Birch Demo gains a weather walk, Dangerous Cavern receives the 0.4.9 changes and BitTitan moves to 0.7.2. Optional graphics are available across the three games. Fabric retains its existing launcher. These are local playtest builds. No upload, account migration or live server change took place.

## First play

- Extract each game to its own short directory. Start **world_playtest.exe** and press **9** for [Rainwatch Bend](RAINWATCH_BEND.md). Existing shortcuts 1–7 still work. Tideglass Atoll was removed during integration and 8 is unassigned. The remaining eight worlds use ten packs including the three rainforest densities.
- Stay on the deck for four minutes or follow the north trail to the jetty. At 90 seconds it rains at the jetty while the deck stays dry. At 120 seconds step back under the roof. At 140 seconds the jetty clears while the deck is wet. Clouds, distant rain, local drops, ripples and sound follow the same moving shower.
- For the [graphics lab](DEVELOPMENT.md#graphics-lab), set `$env:BIRCH_GRAPHICS_LAB='1'` in PowerShell, launch a game from that shell and press **F12** in play. Use **Page Up/Down** for presets, arrows to adjust, backslash to compare with Current, **Home** to reset and **F9/F10** to save or load a local profile. Hiding the panel keeps the trial active. Start normally for the default look.
- Start **dangerous_cavern.exe** for Birch Brook or **bittitan.exe** for BitTitan. Use **run-fabric.cmd** in the Demo package to start Fabric.

## Dangerous Cavern 0.4.9

The [15-item list](DANGEROUS_CAVERN_0_4_9.md) remains open for play acceptance. These are the implemented changes and the limits of the automated evidence.

| Item | Candidate result |
| --- | --- |
| Active buffs | Five simultaneous effects retain their icons, labels and individual countdowns. Tests cover expiry and capacity. |
| Inspection | Middle-click shows the target under the held item details in solo and co-op. Tests clear stale panels on target change, occlusion, death and travel. |
| Roles | The Skipper, Creelback, Shade and Hart display Skirmisher, Defender, Harrier and Charger with behavior hints. Boss status stays separate. |
| Damage | Restored the direction of incoming damage in co-op and the on-screen vignette. Check legibility with a second player. |
| Zoom | Projection tests cover magnification and the eased return to the original view. A matched landmark check in both modes remains open. |
| Footsteps | Grounded movement makes steps in solo and from accepted co-op movement. Tested cadence and muting. Check the mix during play. |
| Fish | Both fish routes stay submerged beside the stacked timber in the packed world. |
| Cooking | The hearth explains the turns and **Pan fish** result. A full Bag leaves the batch ready for collection. Tests check retry and one-time consumption. |
| Town lights | Lamps reach the approach before entering the town. Check the transition on the way in and out at night. |
| Torch | Peers see the held torch and its lit state. The flame and terrain illumination turn off independently of the held model. Portable lights remain visible beyond the town volume. |
| Cave bat | The replica uses the host tick to animate the bat. No extra simulation tick is needed. |
| Hollow Hart | Head and antler contact regions follow the visible windup and charge. Tests cover contact and near misses. |
| Disconnects | Fixed two resume failures involving a delayed reply and a complete grant followed by a close. Progress survived local reconnection. The original December 13 drop remains unattributed. |
| Level formula | [Per-level costs and inclusive thresholds](../games/dangerous_cavern/README.md#solo-and-co-op-are-one-game) are documented through level 10. Boundary, saved XP and shared awards have tests. A two-client cave segment recorded gains of 52 and 40 XP from level 1. Full milestone comparisons remain open. |
| Balance | Fixed-cadence simulations measured 66.38, 50.46 and 39.18 seconds for the Hart with one, two and five players. No balance retune. Compare uninterrupted runs at similar levels and record encounters, damage, XP and elapsed time before tuning. |

**Input timing.** The client places keyboard transitions into the elapsed simulation ticks using event age. In the [controlled comparison](CAVERN_INPUT_TIMING.md), 24 of 24 test transitions reached the co-op stream by frame end, up from 12 of 24. Solo movement matched the prior trace byte for byte. The report did not identify a build or device. Physical input-to-display latency and the cause of the reported solo delay remain unknown.

**Recovery.** The snapshot timeout is three seconds, the client retry window ten seconds and host grace fifteen seconds. Tests exercised a slow grant, expiry, focus loss, fresh input after resume and progress across worlds. A completely lost grant can still require signing in again. Keep opt-in connection traces private. The local two-socket check matched client and host records via temporary connection numbers. A live relay run and uninterrupted Brook → Cathedral → Hart → Brook runs remain open.

## BitTitan 0.7.2

The [audit](research/bittitan/README.md) used 0.7.1 as the comparison build. Focus now has a distinct centered dot. Each fresh local confirmation can pulse separately, including multiple contacts in a poll. Deployment resets feedback. Tests cover stale, duplicate and rejected events and attribution to the local player.

The extracted Windows build passed `--check`, both replay sizes and `--basin-check`. Sunspire took 2,322 ticks. The 15-hit Gauntlet took 2,728 ticks and the Skyhook release measured 26.5208 m/s, matching the baseline. The two- and five-client checks covered scoring once, a refused sixth join, respawn, disconnect and late join. Eight quiet and busy A/B/C/D recordings matched −23 LUFS without clipping, drops or stale cues. The existing mix stays until a shuffled headphone and speaker comparison shows a clear improvement.

## Rendering and weather evidence

- Game and world profiles support saturation, warmth and lift. Sun shadows, bloom, soft blend, distance blur, ink and banding are opt-in. Unsupported effects report their status. The weather walk works on Current.
- Vulkan renderer tests covered odd dimensions, 1× and 4× MSAA, missing resources, retry, depth, shadows and exact reset. All 69 neutral captures matched before the version bump. Across three final runs, 67 images were always byte-identical to the baseline. The HUD changed at the version label. The Vista sunset matched once and showed different hillside detail twice. The fixture starts drawing once the player can enter the scene. It does not establish a fixed set of loaded columns. The exact cause of that variation remains open. The eight SPIR-V files used by the games matched regenerated shaders.
- The complete 256-column Rainwatch pack, weather phases, drift across the repeat, shelter edits, glass and foliage, eviction, reload and a walk over both approaches have automated checks. [Native stills](RAINWATCH_BEND.md#the-first-four-minutes) show the deck, jetty and shelter.
- The opt-in `Rainwatch.DISABLED_WeatherPresentationCpuBenchmark` passed separately. Across three paired runs of 96 samples per setting, the largest wet-minus-dry p95 presentation CPU differences were +0.063 ms at 450 m and +0.253 ms at 8,192 m. GPU time and full-frame p99 remain unmeasured. A continuous four-minute playthrough and warmed cross-game graphics comparisons remain open.

## Windows verification

The local build used the Windows Release preset, VS 2022 Build Tools 14.44, a Ryzen 9 5900X and Vulkan. The compiler for the eight active shaders was glslang 16.6.0. The local evidence is in `artifacts/birch070/`. The commands below assume the configured checkout, local sockets for network tests, and an offscreen graphics session.

```powershell
$release = 'build/windows-release/Release'
$cmake = '.tools/python/cmake/data/bin/cmake.exe'
$env:SDL_VIDEO_DRIVER = 'offscreen'
& $cmake --build --preset windows-release --parallel 1
& $cmake --build --preset windows-release --parallel 1 --target bittitan birch_world_packs
& "$release/render_tests.exe" engine/shaders artifacts/birch070/neutral-final
& "$release/render_tests.exe" engine/shaders artifacts/birch070/graphics-final --graphics
& "$release/rainwatch_tests.exe" --gtest_also_run_disabled_tests '--gtest_filter=Rainwatch.DISABLED_WeatherPresentationCpuBenchmark'
& "$release/world_playtest.exe" --rainwatch-bend --frames 15 --weather-second 120 --still --capture storm.bmp --audio-off
py -3 -B scripts/package.py --preset windows-release --skip-build
```

Use a fresh shell for interactive play. [Packaging](PACKAGING.md) describes separate game components and archive verification. [Input timing](CAVERN_INPUT_TIMING.md#reproduction) and the [BitTitan comparison](research/bittitan/README.md#bittitan-072-comparison) have focused commands.

- The Windows build and direct Vulkan checks passed. Both changed Go services passed `go test ./...`. Python tooling passed 18 checks and skipped the POSIX launcher on Windows. The combined `scripts/check.py --gpu` command stopped at repository formatting differences, including unchanged `app/alpha_console.cpp`. The direct checks ran separately.
- CTest after removing Tideglass registered 524 cases. **522 passed, zero failed**, one optional licensed-font fixture skipped and the disabled Rainwatch benchmark passed in its separate run. The 228.56 s suite included campaign networking, bootstrap, presentation, network package B, Mountain Vista flight and BitTitan co-op. The previous Tideglass-specific tests left with the world. No test filter was used for the final suite.
- `full4.log`, `picker-final.png`, `graphics-final.log` and `neutral-final*.log` cover the build, eight-row picker and renderer. `rain-tests3.log` and `rain-performance.log` cover weather. `dc-focus.log`, `clocked.log`, `dc-trace.log` and `audio.log` cover Cavern. `bit-candidate-replay*.log` and `basin-candidate.log` cover the extracted BitTitan build.
- On this PC, a Cavern title capture with a 206-character executable path stopped during startup. The fault occurred in the AMD Radeon Settings host service library `amdihk64.dll` version 2.00.00.1788. Short-path extractions launched and produced identical arrival captures through RC2. RC3 also launched from a short path. Use a short extraction directory if affected. The reproducer does not establish a general Windows path limit.

### Cavern RC3 HUD follow-up

The Cavern client now rounds the tracks and fills for health, class resources, timers, XP and bosses. Cast bars and the two top readouts have rounded corners. The game enables this in solo and co-op. The original bar style remains the default for other games. The thin, voxel-shaped enemy indicators retain their separate style.

After the full suite above, the RC3 rebuild passed 36 `PlayerUiRelease` tests and six focused CTest cases covering Cavern HUD, rendering, lighting and shared presentation. A one-pixel fill stays inside the track. Captures show 24 / 100 Focus, a 16 HP loss, Old Knock and the Brook HUD. The extracted RC3 client rendered the Bullseye preview in a fresh temporary directory. See `bars-player-ui.log`, `bars-ct.log`, `cavern-meter-comparison.png` and `dc-rc3-temp.log`. The full suite and a live co-op session were not repeated for this presentation change.

### Rainwatch cloud motion in the local build

The rebuilt `build/windows-release/Release/world_playtest.exe` includes a crosswind and a separate 3,200 m cloud range. The Demo archive below predates this change. Use **9** to watch from the deck. The rain schedule and world pack are unchanged.

Compare `--rainwatch-bend --frames 15 --weather-second 0 --still --view-distance 450 --audio-off --capture deck0.bmp` with a second capture at 5 seconds. In 1280 × 800 Vulkan captures, two edges just right of the sun moved 22 and 32 pixels left, up from about one pixel of horizontal motion. At 8,192 m the same edges moved the same distances. At 450 m both builds loaded 81 detail columns and four distant patches.

The local `artifacts/birch070/clouds/rainwatch-4x.mp4` compares one captured view per second for 20 seconds. All 32 focused tests passed, covering wind and range defaults, cloud motion at tile and cycle boundaries, the rain front, the picker and rendering. In the separate CPU benchmark, the largest paired p95 increase over static skies at 450 m was 0.168 ms. At 8,192 m, the static reference draws clouds farther out than Rainwatch and took more CPU time in all three pairs. See `clouds/ctest.log` and `clouds/performance.log`. The earlier full suite and packaging checks apply to the archives below.

### Gullrock Light in the local build

The [lighthouse island](DEVELOPMENT.md#gullrock-light) now uses the former empty **8** slot. The local picker has nine worlds and eleven packs. Rainwatch Bend keeps **9** and its fixed afternoon. The archived Demo below predates Gullrock.

The day and storm now run at **1.5×** by default, completing a cycle in 80 seconds. **F5** toggles the 6× preview (20 seconds per cycle). **F12** opens the Graphics Lab on the island. The island uses an opt-in wind sample for moving voxel tufts, breaking waves, diagonal rain and coastal audio. Local shelter uses roof and upwind height samples. Gulls and the rotating beacon stay on the normal play clock.

Windows Release verification covered 96 packed terrain comparisons and 65 focused CTest cases, including the walk from the lookout to the tower and porch, day rollover, wind, voxel faces, lightning, sound, the picker, render checks and Fabric. The local `artifacts/birch070/gullrock/Gullrock-Light.mp4` contains one full cycle captured at 24 fps using the offline mixer. See `ctest-storm.log`, `verify.log` and `film.log` in the same directory. The updated packager and the full cross-game suite have not been run for this follow-up.

## Verified local archives

Use these files for this candidate. Earlier working archives from the same session are superseded. Each ZIP has a matching SHA-256 sidecar. The final archive check matched executables, all eight active shaders and each included pack against the Release build. No Tideglass files were present.

| Windows ZIP relative to the checkout | Entries | SHA-256 |
| --- | ---: | --- |
| `build/package/birch-0.7.0-windows-x86_64.zip` | 64 | `37322ff90ec1e2dc2b98770941404883d23511fe3d670e66e6751181b5fd80d6` |
| `artifacts/itch/Dangerous-Cavern-0.4.9-windows-x64-rc3.zip` | 78 | `ca136852d87096b0f6ba7e953c1550f791f6de92e55e597839cd85be45b3296d` |
| `artifacts/birch070/BitTitan-0.7.2-windows-x64-candidate.zip` | 50 | `55c750aca6338ca7134aef802e37c9fd6a5eef8176ff86e231e70486f3ee5a48` |

The extracted Demo loaded Rainwatch at 120 seconds from an unrelated working directory. Fabric validated and completed 120 headless ticks. Separate Vulkan smoke captures covered Fabric cameras 1–3. The Demo source manifest matched 588 files, including 14 explicitly listed candidate inputs, at packaging time before the Cavern RC3 HUD follow-up. See `package.log` and `archive-verify.log` for that earlier verification. The RC3 ZIP was checked separately against its rebuilt executable, both packs and all eight active shaders.

## Release decision

Keep the three archives for local testing. Before public release, check a clean Windows machine, live play and audio, an uninterrupted two-player trip and a separate reconnect through a real relay. Validate older saves on copies. Linux hosting, macOS and Metal have not been qualified here. No live service has been changed.

Keep Cavern 0.4.9 paired with its matching host and account helper, view protocol 14, and Brook 14 / Knockwater 6 content. The player ZIP omits private host binaries and traces. Back up saves before migration. For rollback, restore matching previous client, host, services and packs together and use compatible save backups. Keep prior Demo and BitTitan archives intact.
