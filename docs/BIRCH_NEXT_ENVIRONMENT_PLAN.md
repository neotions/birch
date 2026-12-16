# Birch 0.7.1 · Weather from the coast to the snowline

**Windows development build · 15 December 2026**

The local Windows development target for [Dangerous Cavern 0.5.1](DANGEROUS_CAVERN_0_5_1_PLAN.md) is **Birch 0.7.1**. [Birch 0.7.0](RELEASE_0_7_0.md) remains the comparison build. Release qualification is open.

## What the update should feel like

Standing on a porch, you can see the wind cross the grass before it reaches you. Offshore, a dark band of rain erases the islands one at a time. The roof keeps the drops off your hands. The sea keeps moving. Far uphill, the same front lays a veil of snow across a pass.

The benchmark is **Gullrock Light**, including the ordinary clear morning when nothing dramatic is happening. Preserve that scene as a comparison world. The goal is to let other worlds direct those effects with their own terrain, time, weather and lighting.

## Starting point before the 0.7.1 changes

Use the [local Gullrock build](RELEASE_0_7_0.md#gullrock-light-in-the-local-build), picker **8** or `--gullrock-light`. [Development](DEVELOPMENT.md#gullrock-light) covers the weather clock and capture controls. The earlier candidate archive predates this scene.

| Observation | Gullrock Light | DC outdoor preview |
| --- | --- | --- |
| Clear daylight ambient gain | 1.17 | 1.00 |
| Weather period in simulation seconds | 120 | 360 |
| Maximum gust added to steady wind | 15 m/s | 4 m/s |
| Overcast profile, direct / ambient gain | 0.12 / 0.64 | 0.24 / 0.78 |
| Grass | Tall wind-shaped patches in an exposed meadow | Same blade animation, shorter growth on sunny ground, checks resident clearance |
| Distant view | Ocean horizon, breakers and gulls, rain curtains, storm sky | Valley shading, local rain and grass, lighthouse beacon |
| Night | Beacon, trail, porch and keeper’s window lights | Local settlement lamps and separate cave lighting |

These were the source settings and draw paths at the start of the work. The final image also depends on the sun, material colors, exposure to wind, terrain composition and camera. Compare the same storm phase in each world. At the demo’s default 1.5× speed, 120 weather seconds take 80 seconds of play.

Follow the [host selection](../app/world_host.cpp), [Gullrock atmosphere](../games/birch_demo/gullrock_light.cpp), [weather](../games/birch_demo/gullrock_weather.hpp), [sky](../games/birch_demo/gullrock_sky.hpp), [coast and grass](../games/birch_demo/gullrock_visual.cpp), [rain and shelter](../games/birch_demo/rainwatch_visual.hpp), [Brook terrain](../games/dangerous_cavern/world.cpp) and [Brook grass](../games/dangerous_cavern/brook_grass.hpp).

## Work split

Build each capability first in the demo and exercise it in the valley. Keep the existing graphics profile as the baseline. Worlds can opt into each effect independently.

| Pass | Birch provides | Dangerous Cavern supplies | Failure to catch |
| --- | --- | --- | --- |
| 1 · Clear light | Outdoor ambient, sky and sun response across the day. Shared wind sampling for vegetation of different heights. | Meadow, forest and grass palettes, sheltered lanes, skyline openings and warm window placement. | A white snowfield loses all relief, the woods look flat or the cave brightens with the town. |
| 2 · A continuous coast | Horizon and foam geometry using authored sea level, shoreline exposure and visible water. Blend distant water into local surfaces. | The bay, rock shelves, surf zones, protected marsh channels, gull paths and beacon position. | Foam crosses a road, waves appear in the mill pond or a swimmer can see under the sea plane. |
| 3 · A moving front | Use the [weather sample](../engine/include/birch/weather.hpp) to drive sky, distant curtains, nearby precipitation, wind, sound and wet surface cues. Give effects a world origin and an exposure test. | Front direction, coastal gusts, low marsh mist, roof coverage and optional offshore thunder. | A curtain follows the camera, rain falls through a porch or a late join starts a second storm. |
| 4 · Snowline | A gradual, position-dependent rain/snow mix under that same front. Bound particle counts and surface sampling. | Elevation range, sheltered bowls, exposed snowfields, alpine vegetation and cabin lights. | A hard change at one altitude, indoor snow or a different storm on either side of the climb. |

Keep the island’s coordinates, lightning sites and lantern posts in demo data. DC owns geography, settlement activity, hidden entrances, expedition rules and PvP. Birch owns movement, collision, streaming and the lifetime of shared rendering resources. The host supplies the common time reference. Clients can draw nearby drops locally. Keep surf and falling snow cosmetic in this pass. Terrain and water queries still decide where characters can go.

## Comparison walk

Record one continuous walk in each build with player controls and the minimap on. Pair short clips from the same stops with stills. Match resolution, field of view, graphics profile, solar hour and weather phase. Record the actual camera position and direction. Compare each revision of a world from its own repeatable viewpoints.

| Stop | Acceptance check |
| --- | --- |
| Gullrock path and DC headland in fair weather | Watch ten seconds of grass, cloud and surf motion. Read the near bank, middle distance and far horizon independently. Repeat at dusk with the beacon crossing the view. |
| Water level, keeper’s porch and marsh | Swim to the outermost reachable rocks. Turn completely around. Check the horizon in clear air, then watch rain cross the headland. Step under cover and back out. |
| Brook bridge and forest fork | See snow above the roofs. Hear the water at the choice of paths. Follow one front past a party member downstream. Neither weather nor the map reveals the cave turn. |
| Snowcap and Bell of Winter | See distant rain while local flakes cross the lamp light. Enter a cabin. Pan over every ridge from the highest reachable ground on Standard, High and Ultra terrain quality. |
| Knockwater and Strange Dimension | Cross indoors during the brightest weather and the strongest storm. Confirm the dark exposure, local lighting, particles and audio remain independent. Return outside to the current phase. |

## Evidence before release

- Keep a clear-day Gullrock reference before moving its effects. Compare against it after each pass. Run a world with the effects off, verify Rainwatch Bend independently and smoke-test Fabric through its existing entry point.
- Exercise fixed weather ticks at the coast, in a clearing, under a roof and above the snowline. Check a paused clock, wind continuity, shelter on streamed terrain and a late co-op arrival. Unknown terrain must never count as confirmed shelter or safe footing.
- Repeat the same Windows x64 route at least three times before and after. Record build, world revision, GPU, settings, p95/p99 and worst frame, terrain memory, uploads, waits, pressure evictions and deferrals. Include turns, backtracking and the descent into town. Measure memory pressure separately with a constrained fixture if the normal route stays under budget.
- Keep automated results, stills, live walks, multiplayer observations and extracted-package checks separate. Record any lost visual detail or frame-time regression and its tradeoff before assigning a release number.

Start with the fair-weather headland comparison. If the scene only works in a storm, revisit the waterline, color, grass and distant terrain before adding more effects.

## Local measurements

The Windows 0.7.1 build shares Gullrock's tower, horizon, wave crests, gulls, rotating light, wind-driven grass and storm presentation. DC supplies the coastal extent and height, the headland and outpost, local light sources and the weather clock. The new optional snow band blends rain and snow with altitude. The active front follows the simulation tick. Underground worlds omit the outdoor presentation. The bell sounds once in the clearing, 302 seconds into each six-minute cycle.

- **Visual checks.** Compared the original Gullrock at weather seconds 0 and 72 with the DC headland in fair weather and rain. Also captured the mill, marsh, Den, Flume, snow road, frozen lake, Bell, Upfall and Strange Dimension. The headland has its own grade, keeper's dwelling and skyline. The two storms differ in time of day and severity.
- **Automated checks.** All 12 Gullrock and wind cases and 8 enabled Rainwatch cases passed. The disabled Rainwatch CPU benchmark was excluded. The column runtime, Fabric validation, renderer, lighting, antialiasing and terrain replacement checks passed.
- **Residency.** A packed out-and-back terrain test peaked at 531,701,040 bytes with the 512 MiB limit and no forced evictions. A separate 448 MiB run peaked at 469,717,440 bytes with 96 evictions. Neither deferred an upload. These are logical terrain residency figures. Transfer buffers, the swapchain and other renderer allocations are separate.

### Uphill frame traces

Ran the same scripted approach to Knockwater three times per configuration on Windows x64, Vulkan, standard terrain, 4× MSAA, audio off. Each trace uses a fresh file with `--frames 1 --terrain-quality standard --cavern-preview trail-walk --audio-off --trace FILE`. Count rows where `event=frame` and `ready=1`. Use nearest-rank percentiles of `frame_ms`. The samples exclude loading. The named route covers the last uphill stretch and stops at the mouth.

Both configurations use DC 0.5.1 and Brook 16. Between sets the separate lighthouse end of the map gained the keeper's porch and grassy verge. The GPU model was unavailable to the local query. This comparison measures the upload change on the same machine. A paired 0.7.0 baseline and full settlement-to-settlement live walks at all three quality settings are still outstanding.

| Staging and run | Ready frames | Median ms | p95 ms | p99 ms | Worst ms | Peak transfer wait ms | Peak upload bytes/frame | Peak terrain bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original 1 | 1,431 | 12.58 | 64.91 | 130.02 | 288.98 | 287.03 | 784,320 | 250,428,720 |
| Original 2 | 1,482 | 12.37 | 67.11 | 109.87 | 309.63 | 306.85 | 451,680 | 243,156,960 |
| Original 3 | 1,595 | 12.38 | 45.67 | 113.33 | 166.03 | 161.37 | 532,680 | 247,882,320 |
| Split 1 | 2,580 | 5.32 | 32.57 | 60.34 | 285.23 | 76.77 | 924,840 | 256,080,720 |
| Split 2 | 1,710 | 8.81 | 64.77 | 107.73 | 436.40 | 220.07 | 1,048,560 | 256,080,720 |
| Split 3 | 2,146 | 5.08 | 47.82 | 89.67 | 234.57 | 144.29 | 1,048,560 | 256,080,720 |

All six runs reached the mouth with zero collision stalls, pressure evictions or deferrals. The local traces are `artifacts/dc051-solo-{1,2,3}.csv` and `artifacts/dc051-small-{1,2,3}.csv`.

**Decision.** Keep four large upload slots and allow sixteen 192 KiB slots for small sections. This adds at most 3 MiB of staging space. Every split run had a lower p99 than every original run. The median of the three p95 values fell from 64.91 to 47.82 ms. The single worst frame rose from 309.63 to 436.40 ms. The longest wait for an offscreen frame fence reached 422.20 ms on that second split run. Investigate pacing on a live display before drawing conclusions about interactive play.
