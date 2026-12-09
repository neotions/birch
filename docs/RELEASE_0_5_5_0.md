# Birch 0.5.5.0 Alpha: Mountain Vista

Mountain Vista is one world in Birch Demo, alongside the other worlds in the
same picker. Its terrain, wildlife and aircraft tuning belong to the demo game.
The engine owns the reusable mount, flight, collision, animation and
streaming capabilities.

## The landscape

The airfield departs south into an open notch. A walkable loop connects the
high meadow to the brook and tarn below, and the cabin, deck, and cliff-to-cliff
zip line stay part of the same place. Lower slopes mix yellow birch and
hardwoods; spruce/fir gives way to granite and low alpine plants uphill.
These bands draw on [White Mountains forest research](https://research.fs.usda.gov/download/treesearch/19584.pdf),
not a reproduction of a real mountain.

The 4,096-column Vista pack holds 113,115 rooted plants, almost 6× as many as
the previous pack. Its busiest column has 63 roots. The 330 authored resident
animals stream with their home columns, including moose, deer, hare, grouse,
squirrels, ravens and brook trout.

## Controls

- **F** boards the one-seat prop plane and dismounts safely at rest.
- Hold **W** to give the plane power. There is no latched throttle.
- **Mouse** steers the plane. **A / D** roll in the air.
- Hold **right mouse** to look around without adding steering input.

Reference: the [Minecraft Simple Planes mod's 5.0 flight change log](https://www.curseforge.com/minecraft/mc-mods/simple-planes/files/3994165)
documents A/D roll but uses different throttle and pitch keys. Birch follows
John's W + mouse mapping.

## Vista benchmark protocol

Keep the render distance, detail radius, worker count, window size, VSync and
MSAA fixed. Record one uninterrupted Mountain Vista visit, with the date, build
revision and pack revision. The native **F6** trace records frame intervals,
terrain residency, memory and collision stalls; **F7** adds segment markers.

1. Start the trace at the deck and mark when you leave for the airfield. Keep
   looking out over the valley as you descend.
2. Mark at the plane before boarding. Depart along the runway and through the
   open valley. Steer and bank while crossing into terrain that wasn't in the
   initial detail radius.
3. Mark again when clear of the notch. Turn back and land at the meadow. Stop
   the trace after stopping and dismounting.

Run the same route twice and label the first process run and the warmed repeat.
Do not call the first run cold disk I/O unless the Windows file cache was also
controlled. Use the results to identify stage-specific hitches, not as an FPS
comparison against a different route. The traces do not measure total process
memory or total device VRAM; the byte columns are the engine's terrain counters.

```powershell
python scripts/summarize_vista_trace.py <path-to-trace.csv>
```

## F3 and stage timings

**F3** opens the frame, streaming, renderer and simulation panels. Press **F4**
while F3 is open to show the cyan prefetch boundary overhead. The square is
clipped at the world edge and tracks the actual observer column, not the orbit
camera. It marks where new detail is requested, not loaded terrain, collision
readiness or the far draw limit. Closing F3 hides it.

New F6 traces keep the original columns. A row is stamped after the current
frame work finishes, before it writes or paces. The interval between two row
timestamps contains this row's work plus the **previous** row's write and
intentional pacing. The legacy `frame_ms` uses an earlier loop checkpoint.

- The top-level phases partition `frame_work_ms`: events/settings, first
  terrain pump, setup/input, simulation, audio, bookkeeping, scene prep,
  entity geometry, distant LOD, hover pick, HUD, draw, and frame tail.
  Mount/engine tick and map timings are nested scopes, not extra time to add.
  Upload includes its own fence wait; draw includes swapchain/fence/submit.
- The trace captures dimensions, MSAA, FPS cap, focus/pause, overlays, tick
  count, geometry counts, and aircraft state. On Windows, QPC/PID/TID let an
  external profiler line up these frames with OS or GPU activity. Main-thread
  cycle count and CPU time are cumulative and aren't display or GPU timings;
  CPU time can be coarse and cycles are not a portable time unit.
- Queue snapshots distinguish queued, working, finished and staged ordinary
  jobs. Worker timing/read-byte/cache counters accumulate accepted results.
  Packed pin includes read and decode; workers overlap each other and the
  main thread. A read may be served by the Windows cache; it isn't proof of
  physical disk I/O.

The repeatable native run uses actual boarding, airplane, physics, streaming
and rendering, with scripted controls and no manual flight. It marks boarding,
liftoff and the end of the run. Use a fresh CSV name each time:

```powershell
.\build\windows-release\Release\world_playtest.exe --mountain-vista --vista-flight-benchmark --terrain-quality ultra --stream-workers 16 --view-distance 8192 --trace artifacts/world-traces/vista-benchmark.csv
python scripts/summarize_vista_trace.py artifacts/world-traces/vista-benchmark.csv
```

The built-in run is offscreen. It isolates in-engine causes without requiring a
pilot, but does not reproduce desktop swapchain waits or prove that a particular
live hitch is gone. Leave F3 off for a clean interactive timing comparison.

## Windows validation

The native Vulkan executable loaded the packed deck at 4× MSAA at all three
quality settings. These are terrain budget charges at the deck, not native
GPU allocations or a complete route benchmark. This counter charges 40 bytes
per CPU DrawVertex; the native terrain vertex payload uses 20 bytes per vertex.
Neither figure includes staging, textures, or driver overhead.

| Preset | Detail radius | Detail columns | Detail budget charge (bytes) |
| --- | ---: | ---: | ---: |
| Standard | 4 | 81 | 296,132,400 |
| High | 8 | 289 | 1,149,298,800 |
| Ultra | 12 | 625 | 2,041,915,680 |

On the real runway, the W-only test lifted off 17.2 m from parking. A straight
departure continued 150 m past parking with approximately 9.7 m of climb and
no terrain strikes. Separate tests verified landing, stopping, dismounting,
steering, A/D banking, and independent RMB camera orbit. A full banked return
to the runway was not exercised.
