# Native World playtest

Windows x64 is the primary play target. Build `world_playtest` with the
`windows-release` preset and use the same launcher for both World modes.

```powershell
py -3 scripts/run.py --world
py -3 scripts/run.py --world --mini
```

Mini shows the full World's four spawn-area columns at the same scale. It includes the
Cove house, crossroads sign, birch, and farm plot. The full world has the three
original road destinations and a spur to Birch Pond. Use `--build-dir` when
launching an explicitly configured CMake build tree.

| Control | Action |
| --- | --- |
| W, A, S, D and mouse | Walk and look |
| Space | Jump |
| Crosshair | Read the name of a plant, NPC, or landmark. Sign blades show destinations. |
| E | Water the half of the plot containing the targeted plant |
| R | Return to the crossroads once its collision is ready |
| [ and ] | Adjust field of view |
| F3 | Show frame-time diagnostics |
| F6 | Start or stop a CSV play trace |
| F7 | Add a reference marker to the active trace |
| Escape | Pause and release the mouse, or resume |

F6 saves to `artifacts/world-traces`. The HUD and console show the filename.
Open the CSV to find F7 markers and see the player position, camera, hovered
entity, garden state, and streaming measurements at those moments. To select a
filename at launch, pass `--trace PATH` to World. An existing file is preserved.

## Verification

After building, run the World regressions with
`ctest --preset windows-release -R "world_play|column_runtime|streaming|crossroads"`.
For a custom build use `ctest --test-dir PATH -C Release -R "world_play|column_runtime|streaming|crossroads"`.
The earlier `crossroads` fixture uses prebuilt geometry. `world_play` exercises the
live builder, worker, controller, hover, and garden. `column_runtime` covers late
and failed uploads, deferred publication, collider ownership, and movement gates.

Use `--replay` for idle, first-route, and repeat-route measurements. The route
waters one half of the garden and follows a road far enough to evict the plot
before returning. Use `--tour` for the four landmarks. The tour runs the fixed
simulation at accelerated speed to check reachability. Use normal-speed replays
for the frame-pacing comparison. `--capture PATH` saves the last frame.

Columns are sampled and meshed on CPU workers with a one-cell absolute-coordinate
border. The engine thread stages GPU uploads and installs Jolt colliders between
ticks. Only collision-ready terrain can support player movement. The simulation
owns plant and NPC state independently of terrain. Fabric has a separate launcher
entry point and uses the authored world path.

World now spans 2,048 × 2,048 × 128 cells. Mini covers four 64 × 64 columns.
Each column holds sixteen existing 32³ storage blocks. Sections stay 16³ and
voxels stay one third of a meter. The ready/prefetch/retain radii are 1/2/3.
On Linux x64, five optimized single-thread builds of the same 64² spawn area
had median sampling-plus-meshing times of 10.46 ms (four 32² columns) and
9.35 ms (one 64² column). Total result storage was 3,471,328 and 3,471,160
bytes respectively. This comparison covers CPU generation only.

From the east sign, climb the original Ember Ridge road to the cairn.
Follow the southern shoulder toward Ember Cliff, descending around its flank
through grassland before the trail rejoins the east road beside the crossroads.
The two approaches share the summit and plaza. The high point is 18 m above spawn.
