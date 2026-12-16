# Terrain streaming and F3

## Change a setting

In Dangerous Cavern, open **Esc → Settings → Graphics → Terrain streaming**.
In Cavern or Birch Demo, press **P while paused**. Select the preset row to
copy a set of values, then adjust any row with Left/Right or the mouse.
Select **Save for next load** and reopen the world. Esc cancels the draft.
The running world keeps its existing worker pool and allocations. This applies
to the next mount, including a zone change. The picker also cycles presets
with Q and fixed worker counts with W. Mini and Laboratory have fixed windows.

The displayed name comes from matching all ten values. A change shows
**Custom** until the values match a preset again. The machine sizes are
tuning targets, not minimum requirements or measured hardware guarantees.
The host never reserves the entire RAM allowance up front.

| Setting | Basic | Ultra · 16 GB | Extreme · 32 GB | Psychotic · 64 GB | Launch flag and range |
|---|---:|---:|---:|---:|---|
| Full detail radius in columns | 4 | 12 | 24 | 44 | `--detail-radius 2-64` |
| Extra retention in columns | 2 | 4 | 4 | 6 | `--retain-extra 0-8` |
| Region width in cells | 64 | 256 | 256 | 256 | `--stream-cells 64\|128\|256` |
| Resident RAM in MiB | 640 | 6144 | 16384 | 32768 | `--terrain-ram-mib 256-49152` |
| Terrain GPU in MiB | Auto | Auto | Auto | Auto | `--terrain-gpu-mib 0` or 512-32768 |
| Upload per pump in MiB | 2 | 8 | 16 | 32 | `--upload-mib 1-64` |
| Auto worker limit | 4 | 8 | 12 | 16 | `--worker-cap 2-16` |
| Fixed workers | Auto | Auto | Auto | Auto | `--stream-workers 0-16` |
| Initial visual radius in columns | 4 | 4 | 4 | 4 | `--warmup-radius 1-12` |
| Commit time in microseconds | 2000 | 2000 | 2000 | 2000 | `--commit-us 250-8000` |

```powershell
.\dangerous_cavern.exe --terrain-quality extreme --stream-cells 256 --detail-radius 28 --terrain-gpu-mib 4096 --diagnostics
.\dangerous_cavern.exe --terrain-quality psychotic --capture-menu streaming --capture streaming.bmp
```

The same parser accepts `basic`, `ultra`, `extreme` and `psychotic`.
Named fields win regardless of argument order. A launch override alone does
not write the profile. Saving a modified terrain configuration commits all
ten values together. Old Standard and High spellings still load. An old
saved Ultra keeps the former 64-cell settings as Custom. Explicit
`--terrain-quality ultra` selects the new profile. Camera distance and haze
remain separate, including for scripted runs. Specify `--view-distance` and
`--haze` explicitly to reproduce a historical screenshot.

## Reading F3

- The left overlay reports feet coordinates, voxel, 32³ chunk, local cell,
  column and streaming width. F4 outlines the clipped primary request window.
  The preset label identifies the requested values. Radius, retention, workers
  and budgets show the active values after mount limits.
- Terrain RAM counts retained voxel, mesh, plant and collision payloads.
  Terrain GPU counts staged and published near buffers. These counters exclude
  other game memory and distant meshes. The jobs graph shows pending work
  relative to available slots. Check pressure deferrals and stalls together.
- The frame graph holds 120 loop intervals with a 16.7 ms guide and a 50 ms
  plot ceiling. P95 uses only collected samples. The second timing graph shows
  terrain pump plus distant LOD wall time on a 0–12 ms scale. Draw, submit and
  swap wait are CPU timings. F6 records traces and F7 adds markers.
- BitTitan keeps its arena resident. Its F3 shares the frame graph and shows
  speed, position and view distance. It has no column or worker controls.

## What changes inside the streamer

The observer's 64, 128 or 256-cell region anchors a square with the
configured radius on every side. At 256, a region spans 4 × 4 columns,
about 85.33 m across. The request window advances four columns at a time.
A radius of 12 therefore requests up to 28 × 28 columns. Every column still
has an independent job, ticket, upload, eviction and edit history. The
32³ chunk format, 16³ mesh sections and 64² pack columns are unchanged.
This experiment measures larger spatial requests. It does not merge disk
reads, repack maps or issue one giant mesh job.

A coordinate index replaces linear lookup. A separate ordered queue ranks
undispatched columns by collision urgency, distance and coordinates. The
ready ring moves on each column crossing, even inside a region. Deferred
warmup demand can return when the observer moves. Additional observers
share overlapping demand. Old tickets cannot publish over newer ones.

The radius and retention are clipped to the mount. Plant-heavy scenes can
further limit optional coverage to protect entity capacity. The initial
visual radius cannot exceed the detail radius. Worlds with a dedicated
prefetch reserve cap it at three. The collision requirement stays independent.
Auto uses half the logical cores, with a floor of two and the selected cap.
A fixed count overrides it. The queue has two result slots per worker.
At 16 workers and 48 MiB per Cavern slot that adds up to 1.5 GiB of potential
in-flight payload outside the resident ceiling.

Auto GPU uses one third of unused reported local budget at mount, subject
to the existing collision floor. Without telemetry it falls back to 512 MiB
(768 MiB in Vista). A manual ceiling can use up to three quarters of reported
headroom, subject to the same floor. Without telemetry the explicit value
is used directly. Allocations can still fail under pressure. The existing
runtime can defer optional columns. A high RAM ceiling cannot guarantee
matching GPU residency.

## Experiment and decision

Tested against Birch main `ff16e11c` with this scheduler patch on Linux x86-64,
AMD EPYC 9V74, GCC 14.2, C++20 and -O2. The CPU census built every authored
Birch Brook column once, sequentially, using the real world provider and
48 MiB build limit. It released each result before building the next. Across
2,025 columns, the sum of BuiltColumn storage was **7.773 GiB**, averaging
3.93 MiB with a maximum of 11.67 MiB. Expanded vertices accounted for
5.364 GiB, equivalent to 2.682 GiB of nominal 20-byte packed vertices.
These sums exclude live physics shapes, allocator overhead, driver memory,
other meshes and temporary staging. They are neither process RSS nor a
successful full-residency playtest.

At spawn column (21, 13), the census gives these demand estimates before
budget enforcement, retention or additional observers.

| Requested profile | Columns | CPU column payload | Packed vertex payload |
|---|---:|---:|---:|
| Basic | 81 | 483 MiB | 162 MiB |
| Ultra | 784 | 3,776 MiB | 1,298 MiB |
| Extreme | 1,800 | 7,125 MiB | 2,445 MiB |
| Psychotic | 2,025 | 7,960 MiB | 2,747 MiB |

The scheduler replay uses those measured per-column costs. At each sample
it drains every ticket synchronously. The crossing route goes from column
(2, 22) to (42, 22) and back, 81 positions. Five repetitions produced
the same counts. Holding the radius at 12 and the extra retention at four
isolates request granularity, including its extra coverage at region edges.

| Cells | Refill steps after spawn | Largest refill | Total columns requested | Peak CPU payload |
|---|---:|---:|---:|---:|
| 64 | 56 | 25 | 1,775 | 3,507 MiB |
| 128 | 28 | 52 | 1,846 | 3,658 MiB |
| 256 | 14 | 112 | 1,932 | 4,117 MiB |

**Counterexample.** Alternate (19, 19) and (20, 20) 80 times. Width 256
and two retention rings produced 9,524 total requests, including the initial
784. Four rings reduced that to 992. The latter keeps both footprints after
the first crossing. The peak grew from 4,148 to 4,447 MiB. Under real pressure
these optional columns could still be evicted.

**Decision.** Start at 256 for the three larger profiles with at least four
extra rings. Keep Basic at 64. Larger regions trade fewer refills for larger
bursts and more work. This is a scheduling experiment with no frame-rate
claim. Before promoting it, compare 64, 128 and 256 on the same Windows
machine at fixed radius, retention, RAM, GPU, workers and camera. Use F6 on
trail-walk, Vista flight and repeated boundary reversals. Check first-playable
time, p95/p99 and worst frame, stalls, pressure, uploads and visible holes.
Prefer a smaller region if 256 adds collision stalls or worsens p99 pacing
without improving visible readiness. Keep visibility prediction and additional
LOD samples separate so this comparison remains interpretable.

## Reproduction

Build the two optional benchmark targets from a configured native tree.
The Windows commands use the existing release directory.

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target brook_column_census stream_region_benchmark
$bin = '.\build\windows-release\Release'
& "$bin\brook_column_census.exe" | Set-Content -Encoding ascii columns.csv
Get-Content columns.csv | & "$bin\stream_region_benchmark.exe" | Set-Content -Encoding ascii regions.csv
```

The Linux CPU run used these direct compilation commands from the repo root.

```sh
g++ -std=c++20 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iengine/include tests/brook_column_census.cpp games/dangerous_cavern/world.cpp engine/src/{world_scene,world,terrain_delta,terrain_views,draw_box,weather}.cpp -o /tmp/census
g++ -std=c++20 -O2 -Iengine/include tests/stream_region_benchmark.cpp engine/src/chunk_streamer.cpp -o /tmp/replay
/tmp/census > columns.csv
/tmp/replay < columns.csv > regions.csv
```

Design references include Epic's [World Partition](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine)
for separate cell size, loading range and streaming priority, and Khronos'
[memory budget guidance](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_memory_budget.html)
for device headroom that can vary during play. The preset values are Birch
experiments.
