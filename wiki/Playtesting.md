# Playtesting

Windows Release keeps a stable folder for both native games. For Birch Demo open
`build/windows-release/Release/world_playtest.exe`. Start in the picker or use
`py -3 scripts/run.py --world -- --mountain-vista`. From a fresh checkout,
[build the game and world packs](../docs/DEVELOPMENT.md#birch-world-and-mini).
The [native playtest guide](../docs/NATIVE_WORLD_PLAYTEST.md) lists all worlds,
controls, and capture commands. For the standalone RPG, open
`build/windows-release/Release/dangerous_cavern.exe` and see the [Cavern guide](../games/dangerous_cavern/README.md).

## Settings and recording

**F3** shows frame, renderer, terrain and simulation panels. **F4**, while
F3 is open, draws the actual terrain prefetch window. It is not the outer
visible terrain limit or proof that each outlined column is loaded.
**F6** records or saves a CSV; **F7** marks a frame. Use the
[phase timing guide](../docs/RELEASE_0_5_5_0.md#f3-and-stage-timings) to
distinguish worker time, main-thread waits and measured frame gaps.
Use the built-in scripted flight for repeatable profiling; no manual flight
is needed. F3 hides the minimap, so keep F3 off when measuring normal gameplay.

## Mountain Vista world

Spawn on the cabin deck. The runway leaves the meadow into an open valley.
**F** boards the single-seat plane, **W** powers it, mouse steers, **A/D** roll,
and right-click orbits without steering. The ridge path and zipline remain on
the ground route. [Mountain Vista release and validation](../docs/RELEASE_0_5_5_0.md)

The [0.5.6 HUD](../docs/RELEASE_0_5_6.md) has a larger pickup action hint and
clearer gameplay numbers. The [0.5.6.1 milestone](../docs/RELEASE_0_5_6_1.md)
does not change the executable, overlay or trace schema.
