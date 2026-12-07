# Native World playtest

Windows x64 is the primary play target. Build `world_playtest` with the
`windows-release` preset and use the same launcher for the realm picker. Select Peaceful Realm, XTREME Mode, Mini, Mountain Vista, or The Laboratory.

```powershell
py -3 scripts/run.py --world
py -3 scripts/run.py --world --mini
```

XTREME uses a fixed amplified terrain definition spanning 65,536 × 65,536 × 512 voxels. For a direct launch pass `--xtreme` or `--peaceful`. [Developer wiki](../wiki/Home.md)

Mini shows the full World's four spawn-area columns at the same scale. It includes the
Cove house, crossroads sign, birch, and farm plot. The full world has the three
original road destinations, a spur to Birch Pond, and the high Spruce Basin road. Use `--build-dir` when
launching an explicitly configured CMake build tree.

The realm picker has short descriptions and uses the 1-5 shortcuts. Escape dims the
scene behind a translucent settings card; native uses the existing UI pass with no
blur pass, while the browser uses a small backdrop blur where supported. Mouse and
keyboard use the same native rows; the darkened world remains visible behind them.

For visual review, the same native draw paths can save either screen without an
interactive window: use
`world_playtest --capture-menu picker --capture picker.bmp` or
`world_playtest --mini --capture-menu pause --capture pause.bmp`.
Use `--capture-menu confirm` for the return confirmation and
`--capture-pond shore`, `underwater`, `creek`, or `loon-dive` for the water views.
Use `--mini --capture-resident Echo --capture echo.bmp` to frame a spawn-area resident.
Use SDL's offscreen driver on a machine with a supported GPU backend.

| Control | Action |
| --- | --- |
| W, A, S, D and mouse | Walk and look |
| Space | Jump on land. Hold to ascend while swimming. |
| C | Hold to dive while swimming. Release to float back toward the surface. |
| Crosshair | Read the name of a plant, actor, item, or landmark. Sign blades show destinations. |
| F / west face button | Interact with the target, such as watering a plot, picking up a berry, or flipping a lever |
| Q / right shoulder | Use the held item |
| Left-click during play | Use the selected Action Bar item |
| Mouse wheel | Select an Action Bar slot |
| Left Alt + left-click a slot | Use that slot's item |
| Left- or right-click an item in the Bag | Use the item's default action |
| M / controller View or Back | Toggle the north-up map |
| B / controller north face button | Toggle the bag |
| R | Return to the realm spawn once its collision is ready |
| [ and ] | Adjust field of view |
| F3 | Show frame-time diagnostics |
| F6 | Start or stop a CSV play trace |
| F7 | Add a reference marker to the active trace |
| Escape | Pause and release the mouse, or resume |

F6 saves to `artifacts/world-traces`. The HUD and console show the filename.
Open the CSV to find F7 markers and see the player position, camera, hovered
entity, garden state, and streaming measurements at those moments. To select a
filename at launch, pass `--trace PATH` to World. An existing file is preserved.

Hold either Shift key to sprint. Escape pauses and dims the scene. While paused,
click the settings rows or use their displayed shortcuts. Press 2 to enter
a custom WIDTHxHEIGHT and 5 to type a vertical FOV. Enter applies the edit.
The F6 and F7 rows start, save and mark CSV traces. Use **Return to Main Menu**
or F8 to leave the world. Choose **No** or press Escape to stay. Choose **Yes**
to save an active trace and reopen the world picker in the same window. Entering
a world starts again at its original spawn with fresh session state. Preferences
stay across realms and restarts. The native picker and pause menu support D-pad
navigation, the south face button to confirm, and the east face button to go back.
The left and right sticks move and look. Start pauses and resumes.

See [the Laboratory buff rooms](RELEASE_0_4_2.md) for the expanded Lab and reset pad.
The [0.4 playtest notes](RELEASE_0_4_0.md#040-alpha-playtest) cover drowning, consumables, and profile location.

## Birch Pond

In Peaceful Realm, take the Alderfen road from the Crossroads sign. At the
Pond sign, take the spur to Birch Pond. Walk straight from the trail down the
low near bank. The shallow shelf slows your stride before the water gets deep
enough to swim. The water is translucent over the shallows and the basin reaches
10 metres. Hold Space to rise or C to dive. The view turns tea-green once
your eyes dip under. Swim straight across to the low far bank, or turn back to
the trail bank. Keep moving toward shore to regain your footing and walk out.
The still surface reflects more of the sky when viewed from a shallow angle.
Aim at the lily pads and sedges to inspect them. A frog
hops between the near bank and shallows. A loon paddles across the near cove,
dives, and resurfaces along the same route.

From Crossroads, head southeast about 10 metres to find the spring. Follow its
shallow creek downhill on the east side of the Alderfen road and pond spur. It
empties into the northeast shore of Birch Pond. Both roads stay dry.

Each new session fills the channel from its spring, prioritizing drops and
limiting how far water can travel without another drop. Water stays in the
channel when its terrain streams out and returns. Once the inlet reaches its
settled state, it keeps its appearance and depth without ongoing per-cell
updates. The pond absorbs the inlet at its shoreline and keeps its authored
water level.

Use `scripts/run.py --world --sprint-replay` for repeated, timed garden routes
with sprint held. Compare with the walking replay on the same hardware.

## Verification

After building, run the World regressions with
`ctest --preset windows-release -R "BirchPond|WorldSession|world_play|column_runtime|streaming|crossroads"`.
For a custom build use `ctest --test-dir PATH -C Release -R "world_play|column_runtime|streaming|crossroads"`.
The earlier `crossroads` fixture uses prebuilt geometry. `world_play` exercises the
live builder, worker, controller, hover, and garden. `column_runtime` covers late
and failed uploads, deferred publication, collider ownership, and movement gates.

Use `--replay` for idle, first-route, and repeat-route measurements. The route
waters one half of the garden and follows a road far enough to evict the plot
before returning. Use `--tour` for the landmark routes. The tour runs the fixed
simulation at accelerated speed to check reachability. Use normal-speed replays
for the frame-pacing comparison. `--capture PATH` saves the last frame.

Columns are sampled and meshed on CPU workers with a one-cell absolute-coordinate
border. The engine thread stages GPU uploads and installs Jolt colliders between
ticks. Only collision-ready terrain can support player movement. The simulation
owns plant and NPC state independently of terrain. Fabric has a separate launcher
entry point and uses the authored world path.

Peaceful spans 8,192 × 8,192 × 256 cells. Mini covers four 64 × 64
columns. Chunk storage and mesh sections stay 32³ and 16³ respectively,
and voxels stay one third of a meter. The ready/prefetch/retain radii are
1/4/6 in the native Standard preset and 1/12/14 in Ultra. The full detail window
publishes before play starts. Finer distant terrain covers the next transition.
The separate render-distance setting reaches 8,192 metres. Read the [expansion notes](WORLD_EXPANSION.md) for the new biome,
structures and wild plants.

Historical column-size comparison: On Linux x64, five optimized single-thread builds of the same 64² spawn area
had median sampling-plus-meshing times of 10.46 ms (four 32² columns) and
9.35 ms (one 64² column). Total result storage was 3,471,328 and 3,471,160
bytes respectively. This comparison covers CPU generation only.

From the east sign, climb the original Ember Ridge road to the cairn.
Follow the southern shoulder toward Ember Cliff, descending around its flank
through grassland before the trail rejoins the east road beside the crossroads.
The two approaches share the summit and plaza. The high point is 18 m above spawn.

## Starter map and biome relief

The [current 8,192-cell composition](WORLD_EXPANSION.md) retains the core
routes from this earlier 4,096-cell map, but translates the authored
coordinates by +2,048 in both X and Z. The map and numeric coordinates below
are historical; use the expansion notes for the new Spruce Basin road.

![Starter roads and lake over sampled ground heights, with a 200 m scale](STARTER_TERRAIN.png)

The relief map covers the entire World at four cells per pixel; increasing Z
runs down the page. Spawn is (2064, 2070), about nine meters from the map
center. The house, birch and garden are in Mini. Follow the south road to
reach the lake landing in 44 m of walking. The first west and east climbs
start near the plaza. Full horizontal path lengths from spawn are:

| Destination | World cell (X, Z) | Path length |
| --- | --- | ---: |
| Forester's Lodge | 1192, 1742 | 314 m |
| Reedwater Station | 2064, 2918 | 314 m |
| Cairnwatch | 3024, 1742 | 343 m direct; 460 m by the southern shoulder |

Birchwood rises across the northwest. The woodland saddle connects its
approach to the fen road west of Birch Pond, giving walkers a loop back to
the plaza. The fen basin continues south past the station. On the eastern
divide two approaches join at the summit, backed by a higher northeast face.
The outer slopes can be trimmed while retaining every road and landing.
Beyond this footprint, design additional areas around new destinations.

In `profile_at`, the color and relief fields share the same three continuously
blended biome weights. Feature sizes below are in voxels. For sine terms,
the scale is cells per radian; one full period is 2π times that scale.

| Region | Shape and tuning |
| --- | --- |
| Birchwood | Two oblique folds with amplitudes 12 and 7 and scales 48 and 81. A 43-cell-high broad hill supports the lodge. Fine weathering has weight 5. |
| Alderfen | Shallow swales with amplitudes 3 and 1.5 at scales 78 and 43. A broad depression leads into the station. Fine weathering has weight 1.5. |
| Ember Ridge | A squared ridge profile at scale 34 gives narrow crests and broad saddles. Exposure to the divide and northeast face varies the amplitude from 6 to 38; a 245-cell noise field bends the crests. Weathering varies from 4 to 10. |
| Birch Pond | The original elliptical basin is 20 cells deep at its center. The west landing eases up 3 cells; the opposite shelf can rise 12 before blending into surrounding terrain. The innermost dry rim meets the waterline. |

The road grade controls the first five cells from the centerline and blends into
the hillside over the next 24. Landmark pads have separate, local blends.
The generation regression samples absolute rise over eight cells in both axes
at 256 points per patch. It checks rolling woodland, gentler fen, two exposed
ridge faces and the sheltered ridge approach. The GoogleTests also replay the
woodland/fen loop, the ridge loop, all destination landings, the four map
corners, and a Jolt teleport to the last column and back.

### Historical 4,096-cell residency measurements

The 4,096² footprint has 64 × 64 possible streaming columns. Each is still
64 cells wide. Mini still covers 2 × 2 columns. The 1/2/3 ready, prefetch,
and retain radii, per-frame budgets, and one-third-meter voxel scale are
unchanged. At the outer edge a coordinate is about 1,365 m, within both the
4,096 m World visibility-query limit and the 100,000 m motor position limit.

Three interleaved Linux x64 Release processes per revision replayed the same
headless garden route twice with two workers, using the same input driver and
tick pacing. Both maps evicted and restored the garden on every pass.
Values are medians. Worker times sum sampling and meshing across workers.

| Measurement | 2,048² (ade142b) | 4,096² |
| --- | ---: | ---: |
| Peak process RSS after two runs | 48.13 MiB | 45.49 MiB |
| Peak engine-accounted CPU residency | 35.78 MiB | 33.93 MiB |
| Peak pending-byte reservations | 32 MiB | 32 MiB |
| First route worker time | 362.7 ms | 336.7 ms |
| Repeat route worker time | 263.5 ms | 262.8 ms |
| Column adoptions, first / repeat | 41 / 32 | 41 / 32 |

RSS includes Jolt, workers and other process allocations. CPU residency and
pending reservations are separate engine counters. Terrain content differs
between revisions, so the small RSS difference is specific to these routes.
The headless comparison has no GPU adapter and does not measure VRAM.
Windows physical-GPU timing remains an open acceptance check.
