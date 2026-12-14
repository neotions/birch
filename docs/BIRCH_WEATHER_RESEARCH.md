# Weather for Birch's existing clouds

**Decision study, 14 December 2026.** [Birch 0.6.8, 04fd841](https://github.com/neotions/birch/commit/04fd8414e3396b72c3cb51e4250df49942940b4d). [Rainwatch Bend](RAINWATCH_BEND.md) is the proposed first consumer. No runtime change has shipped from this study.

Keep the three voxel cloud families, their shapes, seed and stepped edges. Drive their drift and opacity, the existing sky light, and a finer band of moving rain from one fixed-tick sample. Give the demo a repeatable passage so a person can see it from two places on the same walk. Keep other worlds on their current defaults.

## Pass 1 — What already works

The [0.3.3 design](RELEASE_0_3_3.md#weather-layer) explicitly left cloud positions fixed. The code still has a useful division between sky color, cloud geometry and time.

| Inspected path | Consequence |
| --- | --- |
| [Clock and state](../engine/include/birch/weather.hpp) · [session tick](../engine/src/world_play.cpp) | `WorldPlay::time()` advances at 120 Hz of simulation. One active minute corresponds to one calendar hour. `WorldClock::set_hour` changes the solar epoch. Drive the front from elapsed simulation ticks so changing the sun cannot replay a shower. |
| [Cloud placement and expansion](../engine/src/weather.cpp) | `sample_cloud` hashes seed, type and signed 640 m tile coordinates. Each type has four reusable variants. Cumulus, stratus and cirrus start at 352, 544 and 672 m, with 32, 32 and 16 m cells. The default seed is 39. Coverage is a **placement probability** for one candidate of each type per tile. |
| [Native host](../app/world_host.cpp) · [renderer](../engine/src/render.cpp) | The host keeps one default `CloudLayer`, then calls `append` and `sample_atmosphere` separately each view. The layer caches only present candidates and refreshes on eye tile or radius change. A simple coverage setter would leave a stationary camera stale. Reconstructing the layer would rebuild all twelve face templates. |
| [GLSL](../engine/shaders/scene.frag) · [Metal](../engine/shaders/scene.metal) | Clouds render after the sky, before opaque terrain, with their own far plane. The sky disk and corona depend on `key.a`, separate from the RGB key light. Still water samples sky color, without reflecting cloud geometry. At zero cycle weight the legacy sky bypasses these atmospheric adjustments. The proposed fixed hour activates the atmosphere path. |
| [Terrain views](../engine/include/birch/terrain_views.hpp) · [live terrain](../engine/src/column_runtime.cpp) | A map may omit a roof. Exterior samples represent base terrain. The resident `solid_ray` rejects lengths above 32 m, and a short clear ray can miss a higher overhang. A cloud, HUD flag or low local brightness cannot establish exposure. |

A cheap first idea was to interpolate coverage toward 1 and reduce directional light. Compare that with a coordinated sky grade and a moving rain band. A fluid solver or volumetric replacement would add a different look and an unproven workload. [Guerrilla's 2017 Nubis presentation](https://d3d3g8mu99pzk9.cloudfront.net/AndrewSchneider/Nubis-Authoring-Realtime-Volumetric-Cloudscapes-with-the-Decima-Engine-Final.pdf#page=69) separates authored states, transitions and regional scheduling. That part translates well. Their [2023 approach to flying inside clouds](https://www.guerrilla-games.com/read/nubis-cubed) solves a different viewing problem. Revisit it only if a game actually needs cloud interiors.

## Pass 2 — Try to get overcast by adding more clouds

### Measured sky, no terrain

These are fixed-camera captures from the [probe](research/weather_probe.cpp) using the current Windows Vulkan renderer and shipped shaders. Eye (252, 31.6, 165) m facing −X, 78° vertical field of view, 768 × 480, 4× MSAA, 450 m terrain setting, 16:45 solar time, cycle weight 1. All four use seed 39, no wind offset and no precipitation. The proposed deck location was used without building the map.

| A · Current defaults | B · All three probabilities at 1 |
| --- | --- |
| ![Blue sky and low sun](images/rainwatch/fair.png) | ![More cloud shapes with large blue openings](images/rainwatch/all-slots.png) |
| **C · More stratus with reduced ambient and key light** | **D · Same placements as C with sky and disk adjusted** |
| ![Dimmer clouds and a bright sun](images/rainwatch/gains.png) | ![Grey-blue horizon behind the stepped clouds, with faint disk](images/rainwatch/bank.png) |

The sun-centre pixel at (341, 152) was RGB (255, 208, 160) in A, B and C. Lowering the key gain to 0.20 in C left a bright orange disk. D changed the horizon and zenith in linear light and reduced the disk weight to 4%, giving (138, 149, 156) there. **D is a useful first overcast endpoint using the existing uniforms.** Its flat horizon still needs a distant rain cue. The study does not prove how it reads against foliage or in motion.

### Measured geometry on synthetic inputs

For each of 1,024 tiles (X and Z −16 through 15), look directly up from its centre at Y = 0. Rasterize the downward-facing quads of that tile on a 40 × 40 grid of 16 m squares and count each covered square once across all layers. This measures the fraction of ground positions with any cloud mesh directly overhead, independent of opacity. It is **not** the fraction of the screen obscured, a meteorological cloud-cover estimate or a rain probability.

| Setting | Cumulus / stratus / cirrus | Overhead footprint | Empty tiles |
| --- | --- | ---: | ---: |
| Default | .53 / .28 / .36 | 19.02% | 220 |
| Rain bank trial | .26 / .60 / .18 | 23.25% | 272 |
| Both sets present during a fade | .53 / .60 / .36 | 26.73% | 131 |
| Every slot | 1 / 1 / 1 | 39.00% | 0 |

The templates tend to overlap near tile centres. Even the fullest setting leaves about 61% of these positions open. The rain bank has **more empty tiles** than the default despite greater footprint. A rule requiring a specific cloud mesh directly above the player would leave dry holes across the front.

### Measured CPU cost

The [same fixture](research/weather_probe.cpp) times only `CloudLayer::append` with a steady clock. Each condition gets a fresh layer, 30 warmup calls and 360 measured calls, repeated three times. Frame i uses eye (630 − 2i, 30, 300) m, aim (1, .10, 0), 78° and 16:9. The sweep crosses X = 0. The layer clamps 1.5 times terrain distance to 1,800–8,192 m. The overlap row draws the union of both candidate sets at normal opacity. It approximates geometry pressure during a fade. No transition code was timed.

| Terrain setting | State | Peak vertices | Median p95 (ms) | Median p99 (ms) | Worst of 3 (ms) |
| ---: | --- | ---: | ---: | ---: | ---: |
| 450 m | Default | 4,260 | 0.053 | 0.082 | 0.109 |
| 450 m | Rain bank | 5,154 | 0.077 | 0.105 | 0.140 |
| 450 m | Overlap | 6,300 | 0.092 | 0.121 | 0.175 |
| 450 m | Every slot | 11,388 | 0.179 | 0.191 | 0.262 |
| 8,192 m | Default | 69,120 | 1.295 | 1.428 | 1.785 |
| 8,192 m | Rain bank | 59,016 | 1.091 | 1.250 | 1.524 |
| 8,192 m | Overlap | 88,890 | 1.749 | 2.069 | 2.265 |
| 8,192 m | Every slot | 176,646 | 4.519 | 4.746 | 5.638 |

These are medians of three nearest-rank run percentiles and the largest individual sample. At 40 bytes per vertex, the long-range peak payload rose from 2.64 MiB to 6.74 MiB when every slot was filled. This excludes working storage, copies and allocation slack. CPU elapsed time includes sorting and expansion, excludes construction, GPU execution, uploads, terrain, game logic and display. The direction of the rain bank's cost change even reverses between ranges. Benchmark both and include transitions.

## Pass 3 — Proposed design after the tests

### Own the weather once

- **Game data** supplies an optional, immutable profile on [WorldSceneProvider](../engine/include/birch/world_scene.hpp), forwarded by `WorldDefinition` and [PackedSource](../engine/src/packed_world.cpp). Use typed C++20 data for the first demo. Validate finite gains, normalized directions, ordered phases, positive periods and bounded strengths on mount. Reject malformed profiles as for existing [lighting](../engine/src/world_scene.cpp). An absent profile keeps the old behavior exactly. Changing this runtime tuning does not require a new pack format.
- **WorldPlay** owns elapsed time. Give the native weather module a pure sampler of profile, tick and horizontal world position. Return a small value containing the regional blend, wind in m/s and local rain intensity in [0, 1]. The session exposes a read-only current sample. Keep shelter as a separate resident query. No mutable global, weather entity per tile, new thread, Lua callback or renderer clock is needed. A fresh mount starts at zero. Future game consequences would read committed integer ticks only.
- **Presentation** takes that same tick for sky, drops and sound. Interpolate for rendering only while advancing. Derive the envelope from tick modulo 28,800. Compute displacement from the *unwrapped* tick, separately, so the wind does not teleport the sky every four minutes. Split displacement into signed whole tiles and a bounded remainder before narrowing to float. Keep the stable hash tied to the moving tile's original ID. The first cycle repeats its timing, without repeating the exact cloud view.

### Animate what is already there

1. Cache the union of the two profile endpoints when the wind-relative eye tile, radius or profile identity changes. For each candidate use the existing stable hash at both thresholds. A cloud shared by both stays solid at its normal translucency. Fade only the entering and leaving sets using a smooth weight, multiplied by the current range fade. Cull invisible candidates before expanding any faces. Preserve the original call for static worlds and the web adapter.
2. Start with one eastward cloud translation of 2 m/s. Subtract displacement from the eye for tile selection, apply the same translation to origins for view culling, face tests, depth sorting and emission. Keep templates grid aligned in their moving frame. Snapping animated vertices to 16 or 32 m would cause visible jumps. Retain the altitude bands and cap. Profile a staggered fade or fewer distant candidates if overlap costs too much.
3. Blend from the actual fair `Atmosphere` to the tested grey endpoint, keeping sun direction and cycle weight intact. Try a smooth build from 12 to 40 seconds and clearing from 146 to 205 seconds. Modulate the sun disk and warm band as well as RGB. Preserve local lights and the user's haze setting. A fixed-hour demo avoids silently changing the legacy lighting path in other worlds.
4. Move rain independently at 3 m/s along the same axis. For local phase `u = cycleSeconds − (xMetres + 48) / 3`, multiply a smooth rise over 0–8 s by one minus a smooth rise over 44–56 s. This analytic field is continuous across the proposed map at the loop boundary. Keep these values in the demo profile. A larger map would need a longer period or an explicit train of fronts. The sequence borrows the visual cue of [high clouds preceding a change](https://weather.metoffice.gov.uk/learn-about/weather/types-of-weather/clouds/high-clouds) and the distinction between [widespread layered rain and isolated showers](https://weather.metoffice.gov.uk/learn-about/weather/types-of-weather/rain/rain-and-showers).

### Show where the rain is

- **Far away**, start with sparse, soft vertical strips over the open oxbow at the leading edge and a receding thinner edge. Depth-test them against the landscape. Test an oblique view from the landing. Don't multiply the whole scene by a camera-local grey filter. At 180 m the standard [fog equation](../engine/shaders/scene.frag) already produces about 0.80 fog weight, compared with 0.25 at 60 m. The moving disturbance on water is the second distance cue.
- **Nearby**, try at most 512 world-anchored streaks within 12 m and 48 short-lived rings on known exposed water. Drive deterministic phases from spatial IDs and tick. Keep vertical paths first. An angled path would need a swept shelter test. Use the depth-tested translucent world stage, separate from background clouds. Check the shader's upward translucent water classification and water ordering before choosing a vertex tag. Cull streaks below the first blocker or water surface. Verify roof, window, submerged and jetty views. [Tatarchuk's rain study](https://advances.realtimerendering.com/s2006/Chapter3-Artist-Directable_Real-Time_Rain_Rendering_in_City_Environments.pdf) motivates the combination of falling rain and surface response. A camera-only indoor switch would erase the rainy view from the shelter.
- **Shelter** needs a trustworthy top surface. For enabled worlds, evaluate a column-local array of highest blocking Y after [applying terrain edits](../engine/src/terrain_column_input.hpp) on the existing worker. A signed 32-bit height for each 64 × 64 footprint costs 16 KiB per column plus ownership and any water data. Count it against worker and resident budgets. Publish and retire with the matching column ticket and edit revision. Distinguish open, sheltered and unavailable. Suppress unverified drops and impacts until ready. Use solid roofs, including transparent solids, as blockers. Allow non-solid foliage through for this first pass. Dynamic roofs and gameplay wetness are out of scope.
- **Sound** can use the fourth registered loop slot. [Birch Demo](../games/birch_demo/audio/hazardous_audio.hpp) uses IDs 1–3 of [four](../engine/include/birch/audio.hpp). Generate one seamless rain bed in the demo, append a stable source before the host publishes its [sound snapshot](../engine/src/world_sound.cpp), and lower it under cover. Add sparse roof taps from the existing drop cue at known eaves. Respect the twelve-source cap, mute, pause, underwater filtering and session teardown. Avoid a sound event per particle.

### Wire the new world through the real entry point

Implement a fresh provider under `games/birch_demo/` with its own identity, height field, vegetation roots, shelter and authored weather. Keep the trail, cues and palette out of generic engine code. Use a typed demo selection for the new choice in [the picker](../app/world_menu.hpp), [launcher](../app/world_main.cpp) and [pack lookup](../games/birch_demo/world_packs.hpp). The current launcher infers Hazardous from an otherwise unclassified non-legacy row. A title-only addition can therefore load the wrong world and run its berry objective. Preserve shortcuts 1–8 and update both the keyboard bound and footer for 9.

Include the provider and complete `rainwatch-bend` recipe with its own revision in [CMake](../CMakeLists.txt) and [packaging checks](../scripts/package.py). Pass spawn orientation, [panel visibility](../app/player_panels.hpp), trace identity and sound through the selected demo session. Reject conflicting world flags. Verify authored and packed mounts agree on the profile as well as cells and views. The existing 96-point pack check alone cannot detect lost weather metadata. No Fabric, campaign, networking or global preference changes.

## Acceptance gates

- **Timing and ownership.** At the same tick and position get the same result at 30, 60 and 120 fps, after skipped presentation frames, pause, a solar rebase and camera teleport. For X = 72, 192, 252 m expect onset at ticks 4,800, 9,600 and 12,000 respectively, with full intensity 960 ticks later. At 90 s the landing is wet and deck dry. At 140 s the reverse holds. Keep geometry continuous through tick 28,800, both signs of tile crossing and long sessions.
- **Appearance and terrain.** Compare fair, rising, peak and clearing views from identical poses at the deck, landing and roof. A stationary player sees motion. A sheltered player sees outdoor rain. Test a roof above 32 m, a transparent solid, an edit, unavailable data, eviction and a late result. Preserve existing static vertex order, shader controls and captured pond and Vista views. If the far edge is lost against fog, improve the localized water and curtain cues before adding geometry to the sky.
- **First performance targets, subject to measurement.** Match three warm repeats per setting, same pack, hardware, resolution, AA, camera path, worker count and phase. Compare weather off, drifting fair, both sets fading and peak rain at 450 and 8,192 m. Aim for ≤0.25 ms and ≤1 ms added weather CPU p95 respectively, and ≤5% added p99 frame work versus the same map with static sky. Record maxima, bytes, queue depths, stale results, audio drops and collision stalls. Instrument cloud and rain work separately because F6 bundles cloud work into draw. If the targets fail, first test keeping the original placements and changing only drift, tint and the rain band.
- **Scope.** Require fresh picker entry, command-line entry, pause, repeated travel to other demos, a packed launch and real walking on Windows. Rebuild and validate GLSL/SPIR-V and Metal together if shader changes prove necessary. Escalate to a spatial cloud field only if the compact presentation fails from multiple viewpoints or a later game needs separated weather regions.

## Reproduction and limits

Windows x64, Ryzen 9 5900X, installed Radeon RX 5700 XT driver 32.0.21045.29003, MSVC 19.44.35230, CMake 3.31.6, Python 3.15.2. Run from the source root in VS 2022 x64 Developer PowerShell after [bootstrap](DEVELOPMENT.md). Use the installed Python interpreter if the Windows launcher alias is unavailable. The standard parallel build stalled after its build-system check here. A single MSBuild worker completed the targets.

```powershell
$python = py -3 -c "import sys; print(sys.executable)"
& $python scripts/native_env.py -- cmake --preset windows-release "-DPython3_EXECUTABLE=$python"
& $python scripts/native_env.py -- cmake --build --preset windows-release --parallel 1 --target world_boundary_regression hazardous_realm_tests world_menu_tests -- /nr:false
& $python scripts/native_env.py -- ctest --preset windows-release --no-tests=error -R '^(WorldWeather|WorldMovement|WorldMenu|HazardousRealm|CoveHouse)\.'
& $python scripts/native_env.py -- cmake --build --preset windows-release --parallel 1 --target render_tests -- /nr:false
$env:SDL_VIDEO_DRIVER = 'offscreen'
& .\build\windows-release\Release\render_tests.exe engine/shaders artifacts/weather-research-baseline
cl.exe /nologo /std:c++20 /O2 /DNDEBUG /EHsc /MT /permissive- /Zc:__cplusplus /utf-8 /W4 /WX /Iengine/include docs/research/weather_probe.cpp /Fo:build/windows-release/ /Fe:build/windows-release/Release/weather_probe.exe `
  /link /LIBPATH:build/windows-release/Release /LIBPATH:build/windows-release/_deps/sdl-build/Release birch_render.lib birch_world.lib SDL3-static.lib kernel32.lib user32.lib winmm.lib imm32.lib ole32.lib oleaut32.lib version.lib uuid.lib advapi32.lib setupapi.lib shell32.lib dinput8.lib gdi32.lib dxgi.lib
& .\build\windows-release\Release\weather_probe.exe
& .\build\windows-release\Release\weather_probe.exe --sky artifacts/weather-research-baseline/deck
```

**Ran** 29/29 selected CTest cases, the existing offscreen `render_tests` including the pond and Vista, and the standalone probe. Vulkan reported a missing `VK_EXT_headless_surface` extension but the offscreen runs exited successfully and produced readable captures. The four BMPs above were encoded as PNGs for the document. The probe passed the pinned clang-format check. Of 19 tests in `tests/tooling_tests.py`, 18 passed and the POSIX-only launcher case skipped on Windows.

**Unverified** live desktop play, new weather motion, rain, shelter, audio, the proposed world, end-to-end performance, other platforms, full check suite and packages. No build or timing result in this report certifies those.
