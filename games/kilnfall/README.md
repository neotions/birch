# Kilnfall 0.4.1

0.4.1 is a Birch compatibility update, with no changes to the two missions or their rules. Kilnfall still links the shared Birch physics, renderer, audio and preferences. Its authored arenas do not instantiate the voxel liquid solver. Run the executable with `--engine-version` to identify the linked build configuration, independently of `--version`.

The verified Windows Release executable is `build/windows-release/Release/kilnfall-birch-0585.exe`. It reports Kilnfall 0.4.1 and Birch 0.5.8.5-alpha. The canonical executable was left untouched.

Native `--playtest` evidence is in `artifacts/kilnfall-birch-0585/`. All five deployments cleared Sunspire's three sectors. Both Gauntlet laps crossed nine gates; the all-target finish rendered 15/15 at 42.65 seconds. The missed-jump recovery, persistent best time, wall recharges, stock settings, six pilot loadouts and offline audio checks passed. The shared slide now boosted to 12.01 m/s in the replay. This was native offscreen verification, not an interactive desktop playtest.

## Prior 0.4.0 build

The verified 0.4.0 executable in this checkout is `build/windows-release/Release/kilnfall-momentum.exe`. The running 0.3.0 playtest holds the normal `kilnfall.exe` filename. Launch the 0.4.0 executable with no arguments to deploy in Rivet. Press **Esc** for the two modes.

**Sunspire assault** crosses an intake trench, a rolling mill and a furnace floor. The two shutter openings sit on opposite sides of the works. Four defenders hold each sector. Clear them and cross its marker to advance. Each of the four Titans and the on-foot pilot can finish the assault.

**Pilot's Gauntlet** starts on foot in a practice bay. Cross the paired green lamps to start the clock. Transfer between shear walls above the inspection shaft, slide under the compression tunnel, then cross the press hall, quench flume and fan gallery to the elevated return gantry. The clock runs for 294 metres along the course axis, up from 98. Nine ordered timing beams prevent shortcuts through the catch floors. Missing a transfer drops the pilot onto a lower deck with stairs back to the running line. The amber plates are scored targets. The practice plate is separate. Each of the 15 scored targets left standing adds two seconds. The finish shows raw and adjusted times. The quickest adjusted time persists across launches in `course-long-01.sqlite` under the Kilnfall user profile. The original short course has a separate record. **G** returns directly to staging.

The course uses locally authored industrial geometry and graphics. The control mapping and route were checked against EA's manual and a published Gauntlet walkthrough. The supplied Respawn video could not be played during this revision, so exact geometry and timing against the recording are unverified. [EA PC manual](https://eaassets-a.akamaihd.net/eahelp/manuals/titanfall-2-pc-ww.pdf#page=2) · [Prima course walkthrough](https://primagames.com/eguides/titanfall-2-eguide/single-player-campaign/the-pilots-gauntlet/prologue) · [Requested recording](https://www.youtube.com/watch?v=5KJmHAxhPNA)

## Controls

| Input | Action |
| --- | --- |
| Mouse / left mouse | Aim / fire the selected weapon |
| WASD / Shift | Walk / sprint |
| Q / E / F | Use the three Titan abilities shown on the HUD |
| V | Toggle between shoulder and cockpit cameras on any Titan |
| Tab | Pause and open deployment, or resume |
| 1–5 in deployment | Start the mission as Wisp, Rivet, Bastion, Kestrel or the pilot |
| 1–5 as the pilot | Equip AR, SMG, Sniper, LMG or DMR |
| 6 as the pilot | Equip the separate Rocket Launcher |
| Right mouse / Space as the pilot | Focus the sight / jump. Press Space again in open air for one extra jump |
| Space in Wisp / Rivet / Bastion | Brace and jump. Heavier walkers take longer to launch and cover less ground |
| G in the Gauntlet | Retry from the staging bay |
| W or Space in Kestrel | Begin the takeoff roll |
| A/D, W/S in flight | Bank to turn, increase or decrease forward speed |
| Space / Left Ctrl in flight | Climb / descend. Release to hold altitude. Hold Ctrl for touchdown over the deck |
| R | Reload, or restart the current deployment after the result |
| Esc | Pause during play, back out of settings or deployment, or resume from pause |
| C or Left Ctrl on foot | Slide while sprinting on the ground. Press Space during the slide to jump |
| Forward alongside a wall while airborne | Run along the wall. Press Space to kick away. In the Gauntlet, holding a wall run for three ticks restores one air jump. Kicking preserves that jump |
| Pause menu | Resume current run, Settings, Sunspire assault, Pilot’s Gauntlet, Quit Kilnfall |

## Deployments

| Slot | Deployment | Armor | Main weapon | Q / E / F |
| --- | --- | ---: | --- | --- |
| 1 | Wisp, light walker | 215 | Pin carbine | Fork arc chains to another defender, Glass fan fires a spread, Leech lance restores armor on a hit |
| 2 | Rivet, medium walker | 305 | Rivet driver | Fuse rocket, Arc snare temporarily immobilizes defenders, Repulsor pushes nearby defenders |
| 3 | Bastion, heavy walker | 435 | Slag cannon | Splinter bank, Cinder torpedo, Fault hammer radial blast |
| 4 | Kestrel, fixed-wing aircraft | 245 | Sunbolt | Flare pod rocket, Prism fan, Flash coil snare |
| 5 | Pilot, first person | 90 | AR by default | Five primary slots plus the Rocket Launcher secondary |

Wisp, Rivet and Bastion stand 6.65, 7.55 and 8.45 game metres tall, against the pilot's 1.72. Their nominal movement speeds are 6.4, 4.95 and 3.95 metres per second. Aim responds immediately, the hull turns toward it and each planted foot stays in world space while its partner swings. Bastion uses diagonal pairs. Kestrel uses Birch's flight frame and movement proposal. Kilnfall owns its cruise height, wingtip sweeps, runway contacts and encounter boundaries.

| Pilot slot | Weapon | Rounds | Behavior |
| --- | --- | ---: | --- |
| 1 | AR | 28 | Balanced cadence, vented rail and open sight |
| 2 | SMG | 38 | Fastest cycling and quickest equip, compact wire stock |
| 3 | Sniper | 4 | Strongest single primary hit, longest interval and deepest focus |
| 4 | LMG | 72 | Sustained fire, side box and visible feed, slowest reload |
| 5 | DMR | 12 | Measured follow-up shots and a compact optic |
| 6 | Rocket Launcher | 1 | Visible rocket travel, splash impact and single-round reload |

Each slot retains its magazine when stowed. Switching interrupts an unfinished reload. The pilot's stow, draw, magazine and support-hand motion share the simulation's weapon timers.

Infantry fire short bursts. Lancers telegraph charged volleys and make a powered sidestep during recovery. Bulwarks launch an explosive charge, then deploy two luminous shutters that absorb part of incoming damage. The defenders evaluate cover and firing positions against mission collision, follow navigable legs around obstructions, and check visibility again at release.

The pilot base speed is 6.85 m/s. Sprint and wall kicks carry momentum through a jump. Ground contact recharges the air jump. In the Gauntlet, an established wall run also recharges it. Releasing forward, reaching the wall edge or kicking lets the pilot carry speed into the next transfer. Shots have an aim impulse layered over mouse input that decays during recovery. Sniper has its own synthesized crack, low body and short reflected tail. The six pilot weapons retain their earlier damage and cadence.

A visible round is a short emissive solid with a local halo. Its artwork advances independently along the resolved shot path. Hits register at the same time as before. Rockets and hostile rounds keep their physical projectile travel.

The pilot gloves, arm segments and grip lugs share each visible item's transform through aiming, kick, switching and reload. The scope uses a separate foreground projection during deep zoom. World aim, projectile rules and the Sniper sound are shared with the previous release.

Kilnfall uses Dangerous Cavern's stock action bar, armor icon, value bars, neutral cards, menu controls and readout style. The Windows development build picks up the same local Berkeley Mono font when available and uses the stock fallback elsewhere. The deployment and race summaries use game-owned layouts.

Six original opaque tiles use Birch's mipmapped voxel array for concrete, painted and bare steel, deck tread and the two accent finishes. Pour joints, drain slots, rivet marks and scuffs are cuts in the surface mesh. During a wall bank Birch's fixed-up camera requires rotating dynamic geometry, which retains the larger modeled details and uses vertex colors for its fine surface finish.

## Build and reproduce

Build the opt-in target from the checkout root. Keep the adjacent `kilnfall-foundry-assets` directory with the executable.

```powershell
cmake --build --preset windows-release --target kilnfall --parallel 1 -- /nodeReuse:false
& build/windows-release/Release/kilnfall.exe --version
& build/windows-release/Release/kilnfall.exe --engine-version
& build/windows-release/Release/kilnfall.exe --check
& build/windows-release/Release/kilnfall.exe --playtest artifacts/kilnfall-momentum/play
& build/windows-release/Release/kilnfall.exe --playtest-small artifacts/kilnfall-momentum/small
& build/windows-release/Release/kilnfall.exe --capture artifacts/kilnfall-momentum/stills
& build/windows-release/Release/kilnfall.exe --sweep artifacts/kilnfall-momentum/sweep
python games/kilnfall/record.py build/windows-release/Release/kilnfall.exe .tools/video-0.5.2/ffmpeg.exe artifacts/kilnfall-momentum/Pilots-Gauntlet.mp4 --gauntlet
```

Normal play uses the executable with no arguments. Capture uses the same game simulation and drawing code at fixed ticks, an offscreen Vulkan renderer and the native stereo mix. The recording script encodes at 30 fps and removes its intermediate frames. All replay movement, attacks, releases, health changes and sector advances go through regular game inputs and rules.

## Windows Release evidence for 0.4.0

The native Release candidate completed both modes on Windows x64. Evidence is in `artifacts/kilnfall-momentum/`. Use the candidate filename for the commands above while the canonical name still points to 0.3.0.

- The course start-to-finish separation measured 98 m in 0.3.0 and 294 m in 0.4.0. The all-target SDL run travelled 321.66 m horizontally through nine gates in 42.57 seconds, including both shear walls, the slide tunnel, the shaft double jump, the flume jump and the raised finish. The recovery run missed the flume jump and climbed back before its next beam. Its raw 34.22 seconds became 64.22 with 15 missed plates. Retry cleared the run and a slower submission retained the saved best after reopening the test database.
- A single jump retained its 10.29 m/s launch and 1.91 m apex at tick 22. Descent fell from 22 to 15 ticks. The two-jump descent fell from 30 to 21 ticks. Passive exits increased from 0 to 2.75 m/s outward on both walls. Kick separation speed increased from 5.00–5.16 to 6.45 m/s. The course replay now presses the shaft boost 23 ticks after takeoff and uses the recharged boost between the shear walls.
- Both walls passed separate SDL tests for spending a boost, sustaining contact, kicking, spending the restored boost and rejecting another press. Releasing a one-tick contact and immediately moving back toward it did not restore a charge. All five deployments also finished Sunspire.
- Both modes produced native frames of the six pilot items during stow, draw, idle, aim transition, full aim, first firing impulse, measured shoulder-kick peak and two reload poses. The 1280 × 720 run loaded local Berkeley Mono. The 800 × 600 run used the stock fallback. Keyboard focus, settings, deployment, Esc and preservation of the current run passed. The visible gloves follow the items in the sampled poses. Item geometry and the edge of the screen obscure parts of the rear glove in some first-person views.
- Identical-camera tile comparisons changed 422,449 close-view and 175,876 normal-view pixels in Sunspire and 671,115 and 375,871 in the Gauntlet by at least 4/255. A real rocket impact illuminated 25,659 surface pixels by at least 12/255. Reversing terrain draw order through 568 pairs of moving player-camera frames at 768 × 432 changed at most four pixels per frame by 16/255, with zero near-plane contacts. This included 128 banked Gauntlet frames. The `camera-sweeps.jpg` and `tiles.jpg` sheets show the captures.
- All 60 selected Birch CTests passed. The Gauntlet MP4 decodes all 1,388 frames at 960 × 540, 30 fps with 48 kHz stereo. Its SDL run uses eased turns and hit every target in 44.38 seconds. These checks ran offscreen. Desktop input feel, live speaker output, and text sizing outside the two sampled resolutions require an interactive playtest.

## Prior Windows Release evidence for 0.3.0

- The canonical `kilnfall.exe --playtest` passed. From the normal staging spawn, the SDL replay transferred left to right, kicked, crossed the tunnel while sliding, spent its air jump over the open gap and landed on the finish deck. The all-target run took 941 simulation ticks, or 15.68 seconds. The zero-hit run took 650 ticks, or 10.83 seconds raw and 40.83 adjusted. Retry cleared the clock and targets. The record survived a database close and reopen and a slower submission.
- The three walkers, Kestrel and the pilot each defeated all 12 defenders and crossed the new route. Rivet took 2,458 ticks, Wisp 2,148, Bastion 2,739, the pilot 1,943 and Kestrel 1,483. A separate defeat replay observed 66 unobstructed enemy releases, attacks after repositioning and actual player damage.
- With the same flat sprint run-up, the previous pilot motor profile travelled 6.44 m. The new single jump covered 7.86 m and the double jump 14.29 m. A third press failed in midair. Wisp, Rivet and Bastion took 6, 9 and 12 ticks to launch and covered 6.16, 4.30 and 3.15 m respectively.
- First-frame and burst renders exercised ordinary attacks in both modes. Consecutive rounds retained positive gaps. At identical effects gain and shot strength, the native stereo mix peaked at −11.35 dBFS for Sniper and −11.49 dBFS for DMR. From 160 to 320 ms their left-channel RMS levels were −31.89 and −52.07 dBFS. The measured camera impulse was 0.098 and 0.043 radians respectively. Both settled below 0.001 radians within 45 ticks.
- Vulkan rendered the comparison views at 1280 × 720, 4× MSAA. The moving explosion light raised 25,512 surface pixels by at least 12/255, peaking at 146/255. Reversing static triangle order over 288 paired player-camera frames produced 120 differing pixel comparisons in total. The worst frame had four. There were zero near-plane contacts.
- The clean Gauntlet MP4 contains 612 frames at 960 × 540 and 30 fps with native 48 kHz stereo audio. Its separate SDL run limited mouse-turn speed and hit all 15 targets in 18.22 seconds. The capture includes the approach to the start and the result. The rebuilt Sunspire capture contains 1,068 frames over 35.60 seconds, including pilot, Rivet and Kestrel gameplay. Both MP4s decoded end to end. The previous Sunspire MP4 and the exact prior 0.2.1 executable were preserved.
- All 59 selected Birch tests passed. The run covered relevant settings, preferences, animation, audio, lighting and player UI cases. The full repository and Cavern suites were outside this run. The checks used an offscreen Windows Vulkan renderer and the native mixer. Live speaker output and hands-on control feel remain for desktop playtesting.

## Prior 0.2.1 verification

The paired blue loading walls on Saffron Quay provide a run on either side. Jump while moving forward beside a sustained vertical surface. The camera banks toward the contact, the run eases downward, and a wall jump carries momentum away. Releasing forward, losing contact or exceeding 75 ticks ends the run. A new wall run requires landing. The pilot uses Birch’s first-person slide with a 1.02 m collision shape. A clean sprint entry briefly adds 12% speed, and Space carries the remaining momentum into a jump. The engine checks standing clearance before rising. Kilnfall still owns its wall-run and jump tuning.

Escape opens pause, returns to pause from deployment or settings, and resumes from pause. Within a setting it cancels the editor first. Resume keeps the current position, health, ammunition, enemies and encounter. Only the deployment choices start a new run. Quit is a separate pause-menu action.

Kilnfall uses Birch's WorldPreferences store, menu layout, choice editor, audio levels and live renderer settings. Settings include resolution, windowed or borderless on the current monitor, frame cap, draw distance, FOV, haze, day/night, AA, vertical-look inversion, master/effects/shore gain, stereo/mono and optional FPS, coordinate and mission-time readouts. Normal launches keep preferences in a Kilnfall-specific SQLite database under SDL's per-user preferences directory. The borderless toggle applies to the current session. The whole mission is resident, so streamed terrain quality and worker counts have no work to control. Birch world trace markers and calendar simulation belong to the world host.

The Windows Release target linked to `build/windows-release/Release/kilnfall.exe`. Its executable code section matched the 0.2.1 candidate used for the native checks. The prior passing 0.2.0 executable and MP4 retained their original hashes.

- `--playtest DIRECTORY` exercised the SDL event path. The pilot entered a slide at 10.73 m/s, travelled 2.15 m and jumped at 9.21 m/s planar speed. The left wall replay kicked off after 14 contact ticks. The right wall replay released after 56. Both camera-bank signs passed.
- The pause replay opened settings, applied a stock frame cap and FOV, visited deployment, returned with Escape, held 40 paused updates, checked mission and actor state and resumed exactly one tick later. The explicit Quit action ended the test. Real desktop fullscreen switching, the live speaker mix and manual play feel were left for the PC playtest.
- `--sweep DIRECTORY` rendered 144 consecutive pilot views and 144 shoulder-camera views in the aqueduct. Each pose was rendered twice with reversed static triangle submission order. Originally 1,047,986 pixel comparisons differed by 16 or more on a color channel, with 24,486 in the worst frame. The repaired surface mesh removes buried and overlapping coplanar box faces and insets paving layers into their substrate. The final sweep counted 416 differing comparisons, at most 11 per frame and zero near-plane contacts.
- All five deployments cleared the mission in native replay. All 57 selected existing Birch tests passed, including stock menu and preference tests. The full repository and Cavern suites were outside this run.

## Prior 0.2.0 verification

During the 0.2.0 iteration, Windows temporarily locked the canonical filename. The final x64 Release objects linked as `build/windows-release/Release/kilnfall-verification.exe` in the same folder and passed the following checks through their normal application entry point. This executable also supports interactive play with no arguments. The later 0.2.1 executable superseded that verification build.

- `--check` completed all three encounters and the victory restart on every deployment. Wisp took 2,115 simulation ticks, Rivet 2,646, Bastion 3,247, Kestrel 1,495 and the pilot 1,948. Each run defeated 12 defenders. An idle pilot took hostile damage, lost at tick 808 and restarted.
- The opening encounter produced 42 unobstructed releases observed in flight. A defender initially behind cover moved to a visible firing position. The checks observed Titan windup, volley, recovery, repositioning and Bulwark shielding in the mission.
- Walker replays checked grounded motion, relative speed, planted contacts, both camera reticles against actual targets and all nine ability triggers. Kestrel tested takeoff, forward translation, banking, landing, cockpit and closed-sector boundaries. The gate test sampled 247.3 metres of flight and a peak of 19.98 metres above the spawn deck.
- SDL key and mouse events passed through the interactive input handler for every pilot slot. Each case equipped, focused, fired, reloaded and verified its own magazine. The aircraft replay also exercised powered takeoff, D banking and V through that handler.
- The GPU capture used Vulkan at 1280 × 720 with 4× MSAA. The static scene contained 19,476 triangles. With actors and particles excluded, switching on a live rocket's single Birch moving point light brightened 26,186 surface pixels by at least 12/255. Peak gain was 92/255.
- All 35 selected existing Birch CTests passed, covering physics, hit queries, lighting, lab animation, aircraft, audio, UI and both Fabric checks. The Cavern and full repository suites were outside this run.
- The delivered MP4 decoded end to end as 1,068 frames, 960 × 540, 30 fps, 35.60 seconds, with 48 kHz stereo AAC. It includes the quay, aqueduct and relay in ground, pilot and fixed-wing gameplay. Human keyboard/mouse feel and live speaker output require an interactive playtest.

The local HUD uses Birch text, rectangles, value bars and hit markers. A future generic magazine readout could accept current rounds, capacity and normalized reload progress, with Kilnfall retaining input, timing, colors and slot names. All changes for this revision live in Kilnfall. Its version is independent of Birch.
