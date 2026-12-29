# Birch 0.8.1 graphics audit

The review starts at `eee9f83`. The integration targets are the native Windows
renderer, Bit Titans and the Dangerous Cavern world host. The support manifest
will determine the release matrix. Fabric and legacy worlds retain their entry
points. See [Native renderer](renderer.md) for the existing draw and upload paths.

## From the pause menu to a frame

Open **Graphics → Lighting** for presets. **Lighting detail** controls sun
shadows, bloom, scattering and lighting on held models. **Render scale**
supersamples the scene while keeping the HUD at display resolution.
**Advanced** changes local shadow detail, the ray budget and adaptation.
**Performance advisor** uses the last gameplay sample. Focus a setting or point to it for help. Choosing an item applies it.
Escape dismisses an open list. Resolution keeps its existing confirmation timer.
Terrain streaming remains independent.

| Lighting | Sun map | Scattering dimensions | Steps | Range | Local views |
| --- | --- | --- | ---: | ---: | ---: |
| Standard | Authored | Off | 0 | — | 0 |
| Low | Off | Off | 0 | — | 0 |
| Medium | 1024² | Quarter width and height | 12 | 24 m | 6 |
| High | 2048² | Half width and height | 24 | 48 m | 7 |
| Ultra | 2048² | Full | 32 | 64 m | 13 |
| Enthusiast | 8192² | Full | 64 | 64 m | 13 |

**Enthusiast is manual.** It requests 400% scene width and height, or 16
scene samples per display pixel before MSAA. At 1080p this draws 7680 × 4320
and resolves it in two 2× reductions. Lighting, textures, geometry and the
first-person model are shaded at scene resolution. Camera depth for effects,
post-processing, air and UI stay at display resolution. The scaled scene uses
separate color, depth, MSAA and optional emission targets. The renderer tries
200%, 150% and native if a request exceeds 8192 pixels on an axis, exceeds
90% of a known process budget including the new allocations, or cannot
allocate a complete set. The advisor shows the effective percentage.
A 4K display can therefore reach 200% with sufficient budget.

For a faster comparison, select Enthusiast and change only Render scale
to 200%. This keeps the large maps and 64 ray samples. At 1080p the scene
drops from 33.2 million to 8.3 million pixels, with the same output size.
Use the advisor after resuming play to check the active scale and GPU time.
Adaptive quality adjusts ray samples only. It never changes render scale.

Local tiles are 192² on the earlier presets. Enthusiast requests 1024².
The 4K and 8K sun maps cover 96 m and 128 m respectively with 25 surface
visibility taps. The original maps cover 64 m with nine taps. Denser local
maps use nine surface visibility taps clamped to each tile. Air steps
continue to use one comparison per light per sample.

These are ceilings. A narrow cone uses one view and a sphere uses six. A
held torch is a sphere even in the spotlight slot. With a cone active, Medium
cannot fit a sphere. High fits one. Ultra fits two. Unmapped lights keep
analytic surface lighting. A local map is redrawn each frame. Sun shafts
fade at the boundary of the independent sun map. Weather increases
density without increasing sample count.

`pause_pages.hpp` routes actions to `world_menu.hpp`. Both pages edit the
same `WorldSettings`. `preferences.cpp` stores validated `graphics_v1` choices
and preserves legacy enhanced lighting and contact keys. An existing lighting
key suppresses first-run selection. A failed database opens in memory. The
runtime applies overrides after the game sets exposure, atmosphere and lamps.
The Graphics Lab can temporarily override this composition. Rendering failures
and adaptive reductions stay out of the save. Compare the request with
`Renderer::graphics_status()` for the effective profile and failure reason.

## Findings and ownership

| Decision | Owner and path | Evidence, risk and regression route |
| --- | --- | --- |
| Fix | Shared host and Bit Titans pause menu | A binary lighting choice bundled exposure, bloom, shadows and contact shading. Keep authored color grading in the game. Exercise Custom, reset and independent terrain choices with `bittitan_menu`, preference and menu tests. |
| Share | `engine/include/birch/light_selection.hpp` | Bit Titans stored combat light history on a thread. Views could affect each other. The game now owns per-view history and supplies identity, scores and colors. The muzzle uses the separate cone slot. The engine bounds the result and resolves close scores. Fixtures use the same selector with immediate weights. Exercise duplicate IDs, repeat draws and isolated views in `Graphics.*`. |
| Keep | Terrain, mesh and material code in `render.cpp`, `scene.vert`, `scene.frag` | Keep packed columns, distant patches, voxel layer and occlusion encoding. Reuse resident geometry for depth. No lighting pass uploads a second scene. Verify terrain replacement, atlas orientation and winding with `terrain_visual_stage` and `render`. |
| Investigate | Upload ring, dynamic geometry and frame fences in `render.cpp` | Extra local views multiply draw calls, particularly for long dynamic caster ranges. Cull terrain per light. Compare draw counts, terrain upload bytes, fence and submission waits on the same route before changing batching. See `RenderFrameTiming` and `app/world_trace.hpp`. |
| Fix | Bit Titans actor submission in `visuals.cpp`, Cavern lamps in `world_host.cpp` | Night actors need to cast when sun shadows are off. Camera-to-lamp occlusion previously attenuated a fixture even with a real map. Use that approximation only for unmapped fixtures. Check the off-axis blocker and fixture selection tests, then walk an actor through a beam at night. |
| Keep | Bit Titans animation, alternate vision, weather and particles | Keep weapon and particle timing, Uplink rain tint, lightning and sky palette local. Rain sampling depends on the arena and its visibility rules. Share the precipitation input. Skip player overrides on tactical and alternate views. Check Uplink, pilot camera and thermal transitions in play. |
| Fix | Depth, water and transparency in `graphics_depth.frag` and `render.cpp` | Ordinary depth excluded translucent water. Include water only for a scattering camera pass. Protect the projected foreground and leave particles translucent. Compare the identical water and particle quad and held mask in `render_graphics`. |
| Share | `engine/src/scattering.hpp`, `local_visibility.glsl`, `scattering.frag` | Held, moving and fixture lights share projection and visibility for scatter and opaque receivers. Check off-axis blockers, enclosed volumes, reach, cube budgets and exact reset. Open questions include seams, fast light replacement and thin foliage at low resolution. |
| Keep | Post-processing and UI | Contact shading precedes scattering. Resolve before bloom, distance filters and sharp HUD. Preserve scene alpha, emission MRT and MSAA. Run `render_graphics`, `render_antialiasing` and the small menu replay. |
| Fix | Shader dispatch, resource lifetime and packaging | Build and ship Vulkan variants together. Metal keeps existing shaders and disables scattering. Optional textures are lazily allocated and retained for reuse. Off skips scattering passes. Cached texture bytes are nominal and exclude driver overhead. Check missing shaders, repeated resize and device teardown. |
| Investigate | Timing, settings defaults and adaptation | SDL submission and presentation waits cannot isolate GPU time. Compare process counters with an independent capture before using any per-pass time claim. Test unknown adapters, monitor changes, cap changes and a paused heavy scene. |

## Interpreting the advisor

The first-launch heuristic considers available process memory, sampleable
depth and drawable pixels per second. It uses Standard on unknown memory.
The target uses the current display rate including fractional rates, limited
by an explicit lower cap, and assumes 60 Hz if unavailable. This leaves
6.94 ms per frame at 144 Hz and 16.67 ms at 60 Hz. A target does not change
the cap. Hardware tiers are provisional.

The Windows sampler collects main-thread CPU time, wall time per frame,
DXGI process usage and budget, and a single process 3D engine counter. The
worker samples once a second. Pause transitions discard mixed windows. CPU
excludes sleeping and other threads. GPU time covers the queue, including
work outside scattering. Do not sum CPU and GPU times. An unavailable or
ambiguous timer cannot establish GPU pressure. Dropdown estimates use
maximum ray iterations, local views and nominal texture size including
shared depth. They are workload estimates, not predicted milliseconds.

Adaptation is off by default. Two successive samples above 103% of the
budget lower the ray count one step. Five below 75% restore a step up to
the selected count. Loss of telemetry returns to fixed quality. No size
change or texture allocation is needed to vary the sample count.

## Verification

Run `py -3 scripts/check.py --scope active --gpu` in the existing Windows
checkout. The optional `games/bittitan/measure-lighting.ps1` replays the
original Standard and enhanced views. Add `-Profiles` for player presets
and a High comparison with only scattering disabled. Use `-Maximum` for
Ultra at native resolution and Enthusiast at 200% and 400%, saved under
`ultra-evidence/maximum`. Each view warms up for 30 frames, then records
three batches of 240 frames. GPU engine timing includes one readback per
batch. Frame percentiles cover submission and queue waits, excluding
readback and file writes. Captures use
`build/windows-release/ultra-evidence/views` for the original pair and
`build/windows-release/ultra-evidence/profiles` with `-Profiles`.

### Pilot firing verification

The old four-metre pilot muzzle light illuminated in all directions. Ten
projected per-block glows and the overall flare fed the bloom pass together.
The pilot now uses a ten-metre cone from the collision-adjusted muzzle to
the sight line, with a single smaller projected halo. The visual change is
independent of firing, recoil and hit simulation. Walker cones use their own
ranges. The gun light remains directional when scattering is disabled.

The profile capture also fires a pilot gun against two neutral surfaces.
The same accepted shot is rendered four times with the effects isolated.
At 1920 × 1080, the fixed frontal wall six metres away and the near floor
produced these RGB values on the development PC.

| Pass | Wall at (960, 540) | Floor at (960, 990) |
| --- | --- | --- |
| No muzzle light | 21, 26, 39 | 23, 29, 44 |
| Direct light | 118, 89, 64 | 23, 29, 44 |
| Direct and scattered light | 137, 102, 69 | 23, 29, 44 |
| Scattering and bloom | 137, 102, 69 | 23, 29, 44 |

The wall outside the cone at (600, 540) stayed at 21, 26, 39. For a replay
without the counter script, set `BITTITAN_LIGHTING_PROFILES=1` for a single
`bittitan.exe --lighting-views <output-directory>` invocation. The four
`muzzle-*.bmp` images use the real first-person model and a test wall.

### Windows GPU measurements

The RX 5700 XT rendered both fixed Bit Titans cameras at 1920 × 1080
with 4× MSAA. The table reports the median of three batch averages for
GPU time, the median batch p95 and p99 submission times, and the worst
single submission across all 720 measured frames per row. Frame times
include waiting for earlier frames. The capture has no desktop present,
game simulation or frame limiter, so these figures cannot predict live FPS.

The last column is the largest of three Windows GPU Process Memory
dedicated-usage samples taken after readback. This is neither the DXGI
budget shown in the menu nor a peak reading. Allocations can be reused
across presets, and the second scene follows the first in one process.
For example, dropping to Low can leave earlier resources allocated.
The native-scale rows through High are from `-Profiles`. Ultra and the
two Enthusiast rows are from `-Maximum` after changing the supersampled
targets to reuse a single set. `Enthusiast-200` changes only Render scale.
High-off uses High with only scattering disabled.

| Camera | Setting | GPU ms | p95 ms | p99 ms | Worst ms | Dedicated MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Downtown | Low | 1.46 | 1.60 | 3.19 | 3.75 | 683 |
| Downtown | Standard | 2.08 | 2.24 | 4.16 | 4.92 | 489 |
| Downtown | Medium | 3.03 | 3.20 | 3.25 | 6.58 | 683 |
| Downtown | High-off | 3.26 | 3.43 | 3.48 | 7.24 | 683 |
| Downtown | High | 3.51 | 3.69 | 3.72 | 7.03 | 683 |
| Downtown | Ultra | 4.29 | 4.45 | 4.49 | 8.78 | 683 |
| Downtown | Enthusiast-200 | 13.43 | 13.82 | 13.94 | 19.14 | 1582 |
| Downtown | Enthusiast | 31.98 | 32.37 | 32.49 | 36.53 | 3060 |
| Heavenfall | Low | 1.25 | 1.40 | 2.70 | 2.71 | 1454 |
| Heavenfall | Standard | 1.87 | 1.88 | 3.26 | 4.15 | 1454 |
| Heavenfall | Medium | 3.71 | 3.88 | 3.97 | 7.98 | 1454 |
| Heavenfall | High-off | 2.85 | 3.03 | 3.27 | 6.62 | 1454 |
| Heavenfall | High | 4.34 | 4.49 | 4.55 | 9.23 | 1454 |
| Heavenfall | Ultra | 6.84 | 7.10 | 7.17 | 13.89 | 1197 |
| Heavenfall | Enthusiast-200 | 18.23 | 18.71 | 18.83 | 24.98 | 1518 |
| Heavenfall | Enthusiast | 33.92 | 34.39 | 34.45 | 39.93 | 3060 |

The 400% scale and 8192² sun map were active for both Enthusiast captures.
Downtown had no local shadow source in view. Heavenfall drew twelve
1024² views. The optional render targets there totaled about 2,182 MiB
by texture dimensions, compared with 76 MiB for Ultra. This estimate
counts one set and excludes other allocations and driver buffering.

Before reusing the large attachments, the first 400% implementation
reported 6,084 MiB of process dedicated memory on both cameras.
GPU averages were 51.49 ms in Downtown and 40.29 ms in Heavenfall.
These are separate runs with a different preset sequence. The 400%
captures matched byte for byte across runs. The scaled targets now reuse
the same attachments in GPU queue order after the previous frame's
blits. Native rendering retains its original buffering.

### Regression coverage and open work

- Four captures on the original Standard and enhanced paths matched
  the pre-change BMPs byte for byte. The enhanced path in this check
  predates the selectable Ultra profile with scattering.
- `render_graphics` moves a point light from behind a wall into the open
  and back with six 1024² faces and 64 steps. The center brightens and
  the final frame must match the blocked frame pixel for pixel. The
  sun-direction test moves a shadow cast by an off-camera object.
- Inspect fast camera travel, cube seams and changing lights in live
  play. Selection favors incumbents and ramps up new sources. It does
  not yet fade out displaced sources before shadow storage is reused.
- Verify the first-run choices on more hardware and monitor combinations.
  These two offscreen cameras on one adapter do not establish release
  tiers. Packaged builds and the pending support manifest need separate
  coverage.
