# Playtesting

From the repository root on Windows x64, build the Release preset and launch the picker.

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/check.py --preset windows-release
py -3 scripts/run.py --world
```

Click a realm or press its number. The loading screen stays up while workers prepare the spawn area and the engine installs collision. For a direct launch add `--peaceful`, `--xtreme` or `--mini`. Use WASD to walk, Shift to sprint, Space to jump and R to return to spawn.

## Settings and recording

World-space XYZ appears opposite FPS. During play, F3 toggles diagnostics and lists frame/streaming counters, reported hardware, and coefficient-driven garden state. Engine-accounted GPU payload is not physical VRAM. See the [font shortlist](../docs/BIRCH_TYPOGRAPHY.md).

Press Escape to open settings. Click **Resolution**, type a window size such as `2560x1440` and press Enter. **Field of view** accepts a vertical angle from 55 to 100 degrees. Escape cancels an edit. In the browser, enter width and height separately and click **Apply view settings**.

1. Click **Start CSV trace** in the native settings or press F6. Resume and walk the route.
2. Press F7 where you feel a hitch, or use **Mark trace** from the menu. The numbered marker identifies that frame in the CSV.
3. Press F6 again or choose **Stop and save trace**. The native app prints the complete path and writes to `artifacts/world-traces/` in a development checkout. In the browser, **Stop and download CSV** downloads the recording.

For a native trace, compare commit on row n with frame interval on row n+1; that interval can also include draw and frame-cap wait. Record independent eviction/return and simulation ticks for each pass. Compare frame time, position, simulation tick, grounded state, collision stalls and commit time around the marker. A slow frame and a tick with little forward displacement are different observations. The Ember Ridge uphill regression measures displacement at 120 Hz. For a repeatable garden walk, run `py -3 scripts/run.py --world --replay`. [Playtest guide](../docs/NATIVE_WORLD_PLAYTEST.md)

## Mountain Vista world

Choose **Mountain Vista** in the native world picker, or run
`py -3 scripts/run.py --world -- --mountain-vista` on Windows. Follow the lighter
trail out of the spruce foothills, around the scree bowl, and up through Granite
Saddle to the summit cairn. The west-facing return trail gives a different
descent. Standard movement controls carry over; use **R** to return to the
trailhead. `--mountain-vista --tour` replays the full loop with the normal
character motor; `--mountain-vista --frames 100 --capture vista.bmp` captures
the stationary trailhead through the ordinary renderer. Add
`--vista-overlook` to capture the saddle looking back down the valley.

This realm is 4,096 × 4,096 × 1,024 voxels at the existing ⅓-meter scale.
The trail rises 460 cells (about 153 m). Mountain Vista is a world in Birch,
not a separate game or renderer. Its terrain, landmarks, route and starting
view are world content. Display defaults, rendering, streaming, and movement
are shared with the other worlds. Use the same Render distance control in any
world. The browser picker does not expose Mountain Vista in this revision.
