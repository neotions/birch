# Native World playtest

Windows x64 is the primary play target. Build `world_playtest` with the
`windows-release` preset and use the same launcher for both World modes.

```powershell
py -3 scripts/run.py --world
py -3 scripts/run.py --world --mini
```

Mini shows the full World's spawn column at the same scale. It includes the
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

Hold either Shift key to sprint. Escape pauses and dims the scene. While paused,
1 toggles FPS, 2 cycles window resolution, 3 cycles the frame-rate cap, and
4 cycles visible distance. Escape resumes. V-sync configuration is deferred.

Use `scripts/run.py --world --sprint-replay` for repeated, timed garden routes
with sprint held. Compare with the walking replay on the same hardware.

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
