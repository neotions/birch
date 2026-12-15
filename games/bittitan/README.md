# BitTitan 0.7.2 on Birch 0.7.0

Launch `build/windows-release/Release/bittitan.exe` and choose **Multiplayer / Cinder Basin**. Sunspire assault and Pilot's Gauntlet remain separate solo modes. Leaving multiplayer returns to the solo menu and preserves your paused run.

## Play together

1. On the host PC choose **Host on LAN**. Enter that PC's local IPv4 address and press Enter. For multiple clients on a single PC choose **Host on this PC** instead.
2. Once deployed, press **Esc → Copy invite**. Share the invite privately with up to four other players on the same trusted network. Resume to play.
3. Each player copies the complete invite, opens BitTitan and selects **Multiplayer → Join from clipboard**. Everyone starts in Rivet. Use **Tab**, then **1–5** to redeploy at the strip as a walker, Kestrel or pilot. Press **R** after defeat.
4. **Esc** stops local input. The world keeps running. A guest can leave and rejoin with the same invite while the host is up. The host's **End world for everyone** closes the session.

This is a guest session using Birch TCP and invites. The invitation grants access for up to 24 hours. Keep it on a trusted network. Traffic is plaintext. There is no public listing, Discord sign-in or saved campaign. Each join creates a new deployment. The host owns the population, shared kill count, movement, damage and ammunition. Closing the host resets the world.

## Cinder Basin

Cinder Basin spans 1,365 metres on each side, half the previous width and length. The summit rises 181 metres above the strip. From deployment, take the left approach past foggy pine groves, timber stations and fire lookouts, or the sunny right approach through sandstone stacks, adobe gates and refineries. The mountain and runway use the same terrain on host and client. The authored population is 243 infantry and 108 Lancer and Bulwark Titans across 81 patrol sites. The radar rotates with your aim. Cyan marks the squad, orange marks Titans and white marks infantry. Each grid interval is 100 metres.

Use 0.7.2 on every PC. The Basin protocol carries the grappling line, wall side, personal awards and each player's recent hit confirmations. Other players can damage you. The host credits **+5** for eliminating a player in any chassis, **+10** for an NPC Titan and **+1** for infantry. Your personal score survives a redeploy and resets on disconnect. The squad counter tracks shared NPC kills only.

### Controls and combat

- **V** switches first and third person on all five deployments. Hold **right mouse** to zoom. Mouse sensitivity follows magnification. The pilot sees a centered red dot in focus and returns to the normal marks during reloads and weapon swaps.
- **Wisp, Rivet and Bastion** keep their short jump on a Space tap. Hold **Space** through liftoff to burn fuel and steer with WASD. Release to coast. A full pack lasts two seconds and refills in one second on the ground.
- **Pilot** can sprint with Shift, slide with C or left Ctrl and jump with Space. Press Space again with a direction to vector the jump kit. Landing or attaching to a fresh wall recharges it. A turquoise bracket beside the reticle shows the attached side. Hold forward through small gaps, then press Space to kick away.
- **Grapple** with R on foot. Aim at a solid surface 3–46 m away, tap R and steer across the pull with WASD. Press R again to coast or Space to release and use an available jump. The line also releases on arrival, obstruction or timeout. A successful latch starts a 2.5 second cooldown. A miss costs nothing. Pilot reload is X. R still reloads vehicles and redeploys after defeat.
- **Descent** eases toward 7.5 m/s for pilots and 10.5 m/s for unpowered walkers. Both brake near a landing. In the flat-deck replay, a double jump took 53 ticks to descend from 3.64 m. A full Wisp burn took 247 ticks to descend from 37.1 m. These are 60 Hz simulation measurements.
- **Kestrel** uses W/S for throttle, A/D to bank and Space/left Ctrl to climb or descend.
- Rounds check for contact along their visible path. Each confirmed hit starts a fading outward pulse on the impact tick. The confirmation sound plays on the same outcome. The host chooses a breakup or detonation on a Titan kill. High-altitude deaths above 45 metres always detonate. The debris and light are cosmetic. The mix includes 21 one-shots and four ambient loops.

After six seconds without damage your armor starts to recover. Defeated enemies return after 90 seconds once living players are at least 45 metres from their post. Redeployment resets only your own loadout. The shared NPC kill count lasts for the session.

## Local build and checks

Run these PowerShell commands from the checkout root. The host command runs until stopped. Port 0 chooses an available port. Supply a local IPv4 after the port for LAN play.

```powershell
& .tools/python/cmake/data/bin/cmake.exe --build --preset windows-release --parallel 1 --target bittitan bittitan_coop_acceptance_tests -- /nodeReuse:false
& build/windows-release/Release/bittitan.exe --check
& build/windows-release/Release/bittitan.exe --basin-check artifacts/bittitan-basin
& build/windows-release/Release/bittitan.exe --overhead artifacts/bittitan-basin
& build/windows-release/Release/bittitan.exe --coop-host 0
# In a second terminal, use the invite printed by the host.
& build/windows-release/Release/bittitan.exe --coop-join '<invite>'
```

`--basin-check` uses the real TCP server and five nonblocking clients in one process. It exercises all deployments, refusal of a sixth player, shared combat, private ammunition, late joining, flight, damage, redeployment and reinforcements. It also tests jet thrust, camera zoom, shared destruction, summit flight, personal scoring, player damage, respawn and replicated grapple attachment and release. It saves offscreen views. `--overhead` projects the upward triangles from the playable arena with map shadows and deployment markers into `basin.bmp` and `strip.bmp`. It also saves `mist.bmp` and `sun.bmp`. Use `record.py` with `--basin` to record both movement and close views of lethal hits. The older two-process Sunspire CTest still checks the pilot protocol independently.

On Windows, stage the opt-in BitTitan install after building `bittitan`.

```powershell
& .tools/python/cmake/data/bin/cmake.exe --install build/windows-release --config Release `
    --component BitTitan --prefix artifacts/birch070/BitTitan
```

The executable loads the adjacent `bittitan-foundry-assets` directory from any working directory. Its materials are local BitTitan textures. The WAVs are generated by `audio.py` and the SPIR-V files are the shared Birch shaders from this build. Distribution includes the repository license, third-party notices, and dependency lock. The [audio comparison](../../docs/research/bittitan/README.md) is a separate local fixture.

### Movement comparison

The `--check` flat-deck replay compares the earlier motor tuning with the current combat controls. It measures 60 Hz simulation ticks to 95% forward speed, the first backward movement after reversing, and a stop below 0.1 m/s after release. The pilot sprints and walkers use normal pace. These figures exclude device, network and display latency.

| Deployment | Accelerate | Reverse | Stop |
| --- | --- | --- | --- |
| Pilot | 17 → 8 | 17 → 8 | 18 → 8 |
| Wisp | 46 → 10 | 49 → 11 | 34 → 8 |
| Rivet | 46 → 14 | 49 → 14 | 34 → 11 |
| Bastion | 46 → 17 | 49 → 18 | 34 → 13 |

Birch's optional `birch/particles.hpp` samples a seeded burst from simulation age into caller-owned space for up to 512 particles. BitTitan uses a 104-spark preset. Only the host's death event is replicated. Dangerous Cavern keeps its existing effects, motor, saves and network format.

### Skyhook checks on 2026-12-14

BitTitan 0.7.1 passed `--check`, `--playtest`, `--playtest-small`, `--basin-check` and 34 focused CTests including the two-process co-op test and Fabric. The SDL replay completed all ten gates on the recovery route and on a 15-hit run with a 26.5 m/s grapple release. The five-client loopback check confirmed one +5 player award, independent scores, respawn and a visible remote grapple. Both 1280 × 720 and 800 × 600 ran offscreen. The full CTest suite, human input feel and separate LAN machines were not tested for this update.

```powershell
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-air/Skyhook.mp4 --gauntlet
```

### Windows verification on 2026-12-14

BitTitan 0.7.0 on Birch 0.6.8 passed `--check`, `--playtest` (1280 × 720), `--playtest-small` (800 × 600), `--capture`, `--overhead` and the five-client `--basin-check`. In the runway encounter the first network confirmation arrived 24 ticks after firing. All five clients agreed on the destruction seed and outcome. Kestrel crossed the 180.6 m summit at 253.9 m. Those figures describe these specific replays.

Run the following from the checkout root to record the native loopback game with its stereo mix. The final four seconds show two close views of Titan kills.

```powershell
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-basin/Cinder-Basin.mp4 --basin
```

All 141 selected CTests passed, including particle sampling, animation, Dangerous Cavern, the two-process BitTitan test and Fabric. The full suite was not run. The tests use offscreen rendering and local network sockets. Human input feel, speaker playback, separate LAN machines and distribution packages remain unverified.

### Prior 0.6.0 verification on 2026-12-14

The canonical x64 Release binary reported BitTitan 0.6.0 and Birch 0.6.8. The five-client loopback check passed, including a shared Titan kill and enemy replacement with a fresh entity handle. A second pair of clients exercised the paced worker and confirmed that movement stopped when input stopped. The offscreen menu replay, Sunspire, Gauntlet and offline mixer checks passed at 1280 × 720 and 800 × 600. The 34 focused CTests passed with local TCP enabled, including the original two-process check and Fabric. Captures are under `artifacts/bittitan-basin/` locally. Separate PCs, human input feel, speaker output, the full suite and packaged distribution remain unverified.

## Prior 0.4.1 build

0.4.1 is a Birch compatibility update, with no changes to the two missions or their rules. BitTitan still links the shared Birch physics, renderer, audio and preferences. Its authored arenas do not instantiate the voxel liquid solver. Run the executable with `--engine-version` to identify the linked build configuration, independently of `--version`.

The verified Windows Release executable is `build/windows-release/Release/bittitan-birch-0585.exe`. It reports BitTitan 0.4.1 and Birch 0.5.8.5-alpha. The canonical executable was left untouched.

Native `--playtest` evidence is in `artifacts/bittitan-birch-0585/`. All five deployments cleared Sunspire's three sectors. Both Gauntlet laps crossed nine gates; the all-target finish rendered 15/15 at 42.65 seconds. The missed-jump recovery, persistent best time, wall recharges, stock settings, six pilot loadouts and offline audio checks passed. The shared slide now boosted to 12.01 m/s in the replay. This was native offscreen verification, not an interactive desktop playtest.

## Prior 0.4.0 build

The verified 0.4.0 executable in this checkout is `build/windows-release/Release/bittitan-momentum.exe`. The running 0.3.0 playtest holds the normal `bittitan.exe` filename. Launch the 0.4.0 executable with no arguments to deploy in Rivet. Press **Esc** for the two modes.

**Sunspire assault** crosses an intake trench, a rolling mill and a furnace floor. The two shutter openings sit on opposite sides of the works. Four defenders hold each sector. Clear them and cross its marker to advance. Each of the four Titans and the on-foot pilot can finish the assault.

**Pilot's Gauntlet / Skyhook** starts in a practice bay. Cross the green lamps to start the clock. Transfer between the shear walls and slide under the low tunnel. Aim at the mint chevrons above the course for grapple shortcuts over the press hall and fan gallery. At the last gap, aim up at the hanging pad and swing onto the left deck, then cut right to finish. The lower route has recovery stairs. The run spans 327 metres along its axis with ten ordered gates. Each of the 15 amber targets left standing adds two seconds. The practice plate is separate. The best adjusted time persists in `course-skyhook-01.sqlite` under the BitTitan user profile. Earlier course records remain separate. Press **G** to retry.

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
| R / X on foot | Attach or release grapple / reload |
| R | Reload in a vehicle, or restart after the result |
| Esc | Pause during play, back out of settings or deployment, or resume from pause |
| C or Left Ctrl on foot | Slide while sprinting on the ground. Press Space during the slide to jump |
| Forward alongside a wall while airborne | Run along the wall. Press Space to kick away. Holding a wall run on a fresh surface for three ticks restores one air jump. Kicking preserves that jump |
| Pause menu | Resume current run, Settings, Sunspire assault, Pilot’s Gauntlet, Multiplayer, Quit BitTitan |

## Deployments

| Slot | Deployment | Armor | Main weapon | Q / E / F |
| --- | --- | ---: | --- | --- |
| 1 | Wisp, light walker | 215 | Pin carbine | Fork arc chains to another defender, Glass fan fires a spread, Leech lance restores armor on a hit |
| 2 | Rivet, medium walker | 305 | Rivet driver | Fuse rocket, Arc snare temporarily immobilizes defenders, Repulsor pushes nearby defenders |
| 3 | Bastion, heavy walker | 435 | Slag cannon | Splinter bank, Cinder torpedo, Fault hammer radial blast |
| 4 | Kestrel, fixed-wing aircraft | 245 | Sunbolt | Flare pod rocket, Prism fan, Flash coil snare |
| 5 | Pilot, first person | 90 | AR by default | Five primary slots plus the Rocket Launcher secondary |

Wisp, Rivet and Bastion stand 6.65, 7.55 and 8.45 game metres tall, against the pilot's 1.72. Their nominal movement speeds are 6.4, 4.95 and 3.95 metres per second. Aim responds immediately, the hull turns toward it and each planted foot stays in world space while its partner swings. Bastion uses diagonal pairs. Kestrel uses Birch's flight frame and movement proposal. BitTitan owns its cruise height, wingtip sweeps, runway contacts and encounter boundaries.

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

BitTitan uses Dangerous Cavern's stock action bar, armor icon, value bars, neutral cards, menu controls and readout style. The Windows development build picks up the same local Berkeley Mono font when available and uses the stock fallback elsewhere. The deployment and race summaries use game-owned layouts.

Six original opaque tiles use Birch's mipmapped voxel array for concrete, painted and bare steel, deck tread and the two accent finishes. Pour joints, drain slots, rivet marks and scuffs are cuts in the surface mesh. During a wall bank Birch's fixed-up camera requires rotating dynamic geometry, which retains the larger modeled details and uses vertex colors for its fine surface finish.

## Prior solo build and recording workflow

Build the opt-in target from the checkout root. Keep the adjacent `bittitan-foundry-assets` directory with the executable.

```powershell
cmake --build --preset windows-release --target bittitan --parallel 1 -- /nodeReuse:false
& build/windows-release/Release/bittitan.exe --version
& build/windows-release/Release/bittitan.exe --engine-version
& build/windows-release/Release/bittitan.exe --check
& build/windows-release/Release/bittitan.exe --playtest artifacts/bittitan-momentum/play
& build/windows-release/Release/bittitan.exe --playtest-small artifacts/bittitan-momentum/small
& build/windows-release/Release/bittitan.exe --capture artifacts/bittitan-momentum/stills
& build/windows-release/Release/bittitan.exe --sweep artifacts/bittitan-momentum/sweep
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-momentum/Pilots-Gauntlet.mp4 --gauntlet
```

Normal play uses the executable with no arguments. Capture uses the same game simulation and drawing code at fixed ticks, an offscreen Vulkan renderer and the native stereo mix. The recording script encodes at 30 fps and removes its intermediate frames. All replay movement, attacks, releases, health changes and sector advances go through regular game inputs and rules.

## Windows Release evidence for 0.4.0

The native Release candidate completed both modes on Windows x64. Evidence is in `artifacts/bittitan-momentum/`. Use the candidate filename for the commands above while the canonical name still points to 0.3.0.

- The course start-to-finish separation measured 98 m in 0.3.0 and 294 m in 0.4.0. The all-target SDL run travelled 321.66 m horizontally through nine gates in 42.57 seconds, including both shear walls, the slide tunnel, the shaft double jump, the flume jump and the raised finish. The recovery run missed the flume jump and climbed back before its next beam. Its raw 34.22 seconds became 64.22 with 15 missed plates. Retry cleared the run and a slower submission retained the saved best after reopening the test database.
- A single jump retained its 10.29 m/s launch and 1.91 m apex at tick 22. Descent fell from 22 to 15 ticks. The two-jump descent fell from 30 to 21 ticks. Passive exits increased from 0 to 2.75 m/s outward on both walls. Kick separation speed increased from 5.00–5.16 to 6.45 m/s. The course replay now presses the shaft boost 23 ticks after takeoff and uses the recharged boost between the shear walls.
- Both walls passed separate SDL tests for spending a boost, sustaining contact, kicking, spending the restored boost and rejecting another press. Releasing a one-tick contact and immediately moving back toward it did not restore a charge. All five deployments also finished Sunspire.
- Both modes produced native frames of the six pilot items during stow, draw, idle, aim transition, full aim, first firing impulse, measured shoulder-kick peak and two reload poses. The 1280 × 720 run loaded local Berkeley Mono. The 800 × 600 run used the stock fallback. Keyboard focus, settings, deployment, Esc and preservation of the current run passed. The visible gloves follow the items in the sampled poses. Item geometry and the edge of the screen obscure parts of the rear glove in some first-person views.
- Identical-camera tile comparisons changed 422,449 close-view and 175,876 normal-view pixels in Sunspire and 671,115 and 375,871 in the Gauntlet by at least 4/255. A real rocket impact illuminated 25,659 surface pixels by at least 12/255. Reversing terrain draw order through 568 pairs of moving player-camera frames at 768 × 432 changed at most four pixels per frame by 16/255, with zero near-plane contacts. This included 128 banked Gauntlet frames. The `camera-sweeps.jpg` and `tiles.jpg` sheets show the captures.
- All 60 selected Birch CTests passed. The Gauntlet MP4 decodes all 1,388 frames at 960 × 540, 30 fps with 48 kHz stereo. Its SDL run uses eased turns and hit every target in 44.38 seconds. These checks ran offscreen. Desktop input feel, live speaker output, and text sizing outside the two sampled resolutions require an interactive playtest.

## Prior Windows Release evidence for 0.3.0

- The canonical `bittitan.exe --playtest` passed. From the normal staging spawn, the SDL replay transferred left to right, kicked, crossed the tunnel while sliding, spent its air jump over the open gap and landed on the finish deck. The all-target run took 941 simulation ticks, or 15.68 seconds. The zero-hit run took 650 ticks, or 10.83 seconds raw and 40.83 adjusted. Retry cleared the clock and targets. The record survived a database close and reopen and a slower submission.
- The three walkers, Kestrel and the pilot each defeated all 12 defenders and crossed the new route. Rivet took 2,458 ticks, Wisp 2,148, Bastion 2,739, the pilot 1,943 and Kestrel 1,483. A separate defeat replay observed 66 unobstructed enemy releases, attacks after repositioning and actual player damage.
- With the same flat sprint run-up, the previous pilot motor profile travelled 6.44 m. The new single jump covered 7.86 m and the double jump 14.29 m. A third press failed in midair. Wisp, Rivet and Bastion took 6, 9 and 12 ticks to launch and covered 6.16, 4.30 and 3.15 m respectively.
- First-frame and burst renders exercised ordinary attacks in both modes. Consecutive rounds retained positive gaps. At identical effects gain and shot strength, the native stereo mix peaked at −11.35 dBFS for Sniper and −11.49 dBFS for DMR. From 160 to 320 ms their left-channel RMS levels were −31.89 and −52.07 dBFS. The measured camera impulse was 0.098 and 0.043 radians respectively. Both settled below 0.001 radians within 45 ticks.
- Vulkan rendered the comparison views at 1280 × 720, 4× MSAA. The moving explosion light raised 25,512 surface pixels by at least 12/255, peaking at 146/255. Reversing static triangle order over 288 paired player-camera frames produced 120 differing pixel comparisons in total. The worst frame had four. There were zero near-plane contacts.
- The clean Gauntlet MP4 contains 612 frames at 960 × 540 and 30 fps with native 48 kHz stereo audio. Its separate SDL run limited mouse-turn speed and hit all 15 targets in 18.22 seconds. The capture includes the approach to the start and the result. The rebuilt Sunspire capture contains 1,068 frames over 35.60 seconds, including pilot, Rivet and Kestrel gameplay. Both MP4s decoded end to end. The previous Sunspire MP4 and the exact prior 0.2.1 executable were preserved.
- All 59 selected Birch tests passed. The run covered relevant settings, preferences, animation, audio, lighting and player UI cases. The full repository and Cavern suites were outside this run. The checks used an offscreen Windows Vulkan renderer and the native mixer. Live speaker output and hands-on control feel remain for desktop playtesting.

## Prior 0.2.1 verification

The paired blue loading walls on Saffron Quay provide a run on either side. Jump while moving forward beside a sustained vertical surface. The camera banks toward the contact, the run eases downward, and a wall jump carries momentum away. Releasing forward, losing contact or exceeding 75 ticks ends the run. A new wall run requires landing. The pilot uses Birch’s first-person slide with a 1.02 m collision shape. A clean sprint entry briefly adds 12% speed, and Space carries the remaining momentum into a jump. The engine checks standing clearance before rising. BitTitan still owns its wall-run and jump tuning.

Escape opens pause, returns to pause from deployment or settings, and resumes from pause. Within a setting it cancels the editor first. Resume keeps the current position, health, ammunition, enemies and encounter. Only the deployment choices start a new run. Quit is a separate pause-menu action.

BitTitan uses Birch's WorldPreferences store, menu layout, choice editor, audio levels and live renderer settings. Settings include resolution, windowed or borderless on the current monitor, frame cap, draw distance, FOV, haze, day/night, AA, vertical-look inversion, master/effects/shore gain, stereo/mono and optional FPS, coordinate and mission-time readouts. Normal launches keep preferences in a BitTitan-specific SQLite database under SDL's per-user preferences directory. The borderless toggle applies to the current session. The whole mission is resident, so streamed terrain quality and worker counts have no work to control. Birch world trace markers and calendar simulation belong to the world host.

The Windows Release target linked to `build/windows-release/Release/bittitan.exe`. Its executable code section matched the 0.2.1 candidate used for the native checks. The prior passing 0.2.0 executable and MP4 retained their original hashes.

- `--playtest DIRECTORY` exercised the SDL event path. The pilot entered a slide at 10.73 m/s, travelled 2.15 m and jumped at 9.21 m/s planar speed. The left wall replay kicked off after 14 contact ticks. The right wall replay released after 56. Both camera-bank signs passed.
- The pause replay opened settings, applied a stock frame cap and FOV, visited deployment, returned with Escape, held 40 paused updates, checked mission and actor state and resumed exactly one tick later. The explicit Quit action ended the test. Real desktop fullscreen switching, the live speaker mix and manual play feel were left for the PC playtest.
- `--sweep DIRECTORY` rendered 144 consecutive pilot views and 144 shoulder-camera views in the aqueduct. Each pose was rendered twice with reversed static triangle submission order. Originally 1,047,986 pixel comparisons differed by 16 or more on a color channel, with 24,486 in the worst frame. The repaired surface mesh removes buried and overlapping coplanar box faces and insets paving layers into their substrate. The final sweep counted 416 differing comparisons, at most 11 per frame and zero near-plane contacts.
- All five deployments cleared the mission in native replay. All 57 selected existing Birch tests passed, including stock menu and preference tests. The full repository and Cavern suites were outside this run.

## Prior 0.2.0 verification

During the 0.2.0 iteration, Windows temporarily locked the canonical filename. The final x64 Release objects linked as `build/windows-release/Release/bittitan-verification.exe` in the same folder and passed the following checks through their normal application entry point. This executable also supports interactive play with no arguments. The later 0.2.1 executable superseded that verification build.

- `--check` completed all three encounters and the victory restart on every deployment. Wisp took 2,115 simulation ticks, Rivet 2,646, Bastion 3,247, Kestrel 1,495 and the pilot 1,948. Each run defeated 12 defenders. An idle pilot took hostile damage, lost at tick 808 and restarted.
- The opening encounter produced 42 unobstructed releases observed in flight. A defender initially behind cover moved to a visible firing position. The checks observed Titan windup, volley, recovery, repositioning and Bulwark shielding in the mission.
- Walker replays checked grounded motion, relative speed, planted contacts, both camera reticles against actual targets and all nine ability triggers. Kestrel tested takeoff, forward translation, banking, landing, cockpit and closed-sector boundaries. The gate test sampled 247.3 metres of flight and a peak of 19.98 metres above the spawn deck.
- SDL key and mouse events passed through the interactive input handler for every pilot slot. Each case equipped, focused, fired, reloaded and verified its own magazine. The aircraft replay also exercised powered takeoff, D banking and V through that handler.
- The GPU capture used Vulkan at 1280 × 720 with 4× MSAA. The static scene contained 19,476 triangles. With actors and particles excluded, switching on a live rocket's single Birch moving point light brightened 26,186 surface pixels by at least 12/255. Peak gain was 92/255.
- All 35 selected existing Birch CTests passed, covering physics, hit queries, lighting, lab animation, aircraft, audio, UI and both Fabric checks. The Cavern and full repository suites were outside this run.
- The delivered MP4 decoded end to end as 1,068 frames, 960 × 540, 30 fps, 35.60 seconds, with 48 kHz stereo AAC. It includes the quay, aqueduct and relay in ground, pilot and fixed-wing gameplay. Human keyboard/mouse feel and live speaker output require an interactive playtest.

The local HUD uses Birch text, rectangles, value bars and hit markers. A future generic magazine readout could accept current rounds, capacity and normalized reload progress, with BitTitan retaining input, timing, colors and slot names. All changes for this revision live in BitTitan. Its version is independent of Birch.
