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
