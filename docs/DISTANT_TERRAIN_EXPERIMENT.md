# Native distant terrain

## Elevation detail in Dangerous Cavern 0.5.1

Birch 0.7.1 uses `relief` by default on the DC overworld, in solo play and
on multiplayer clients. This changes only how terrain looks. A player on
Standard keeps the same four-column radius for fully loaded terrain.
Knockwater, the Strange Dimension and the native demo retain their own defaults.

| Standard with `fine` | Standard with `relief` |
| --- | --- |
| ![Smooth peak on the eastern approach](images/dc-relief-valley-fine.png) | ![Rock ribs and ice ledges on the same approach](images/dc-relief-valley.png) |
| ![The west face from the Snowcap path](images/dc-relief-snowcap-fine.png) | ![The same path with ice steps and exposed granite](images/dc-relief-snowcap.png) |
| ![The tower collapses to a single tip](images/dc-relief-gullrock-fine.png) | ![Gullrock from the same bend with its lantern and red bands](images/dc-relief-gullrock.png) |

A column is 64 × 64 voxels. The renderer checks its highest exterior sample,
including the rim shared with neighboring columns. A sample at least 24 m
above the camera selects 8-voxel ledges (2.67 m) in place of 16-voxel
interpolated terrain (5.33 m). The column stays raised until the crest is
less than 16 m above the camera. Each patch caches the next threshold in
either direction. Bobbing or jumping within that interval costs no rebuild.

- The renderer considers up to 4 × 4 patches around the nearest patch
  intersection. Each patch covers 8 × 8 columns. The outer terrain stays on
  the 32-voxel grid. The three intermediate edge points follow the outer
  polyline, including when only one side has finished uploading.
- Classification uses the packed exterior grid. It cannot see a peak that
  falls entirely between samples. Only the join to a published near column
  reads precise one-cell edge profiles. No extra physics or foliage streams
  are started. `distant_raised_columns` counts prepared columns, including
  those currently covered by published near meshes.
- Gullrock uses its shared voxel painter to build the tower once. The height
  mesh represents the ground underneath. Each part of the tower shares its
  column's draw range. When one column publishes, the other piece remains
  visible, and eviction reverses the handoff. Both pieces use the same
  silhouette and band heights as the real tower.
- The scene supplies immutable structure meshes that live for the session.
  Explicit `--distant-lod fine` restores the previous representation for comparison.

To repeat the valley, Snowcap and marsh captures in Windows Release, use a fresh
capture name for each run.

```powershell
$game = '.\build\windows-release\Release\dangerous_cavern.exe'
foreach ($mode in 'fine', 'relief') {
    & $game --audio-off --distant-lod $mode --frames 45 --still --still-hour 10 --cavern-preview brook --view-distance 1200 --haze light --still-camera 471 40.4 332 503 64 431 86 --capture "valley-$mode.bmp"
    & $game --audio-off --distant-lod $mode --frames 45 --still --still-hour 10 --cavern-preview snowcap --view-distance 1200 --haze light --still-camera 645.17 102.52 608.17 527.67 169 545.5 62 --capture "snowcap-$mode.bmp"
    & $game --audio-off --distant-lod $mode --frames 45 --still --still-hour 10 --cavern-preview gullrock-approach --view-distance 450 --haze normal --still-camera 353.5 39.7 330.5 237 57 347.66 32 --capture "tower-$mode.bmp"
}
```

## Original native presets

Alpha 0.0.2 already draws distant, visual-only terrain outside the resident
collision area. This experiment does not change the camera distance, renderer
default, near-column workers, simulation, or Mini. The browser continues to use
the Alpha geometry.

Use the same Windows Release executable, camera, range, settings, and machine
for three runs:

```powershell
world_playtest --peaceful --ridge-view --frames 120 --view-distance 450 --distant-lod alpha --capture alpha.bmp
world_playtest --peaceful --ridge-view --frames 120 --view-distance 450 --distant-lod fine --capture fine.bmp
world_playtest --peaceful --ridge-view --frames 120 --view-distance 450 --distant-lod stepped --capture stepped.bmp
```

- `alpha` uses the original 32-voxel interpolated geometry.
- `fine` is the native demo default. It uses 16-voxel interpolated geometry within one patch of the observer's
  patch, at most nine refined patches. The outer window is unchanged.
- `stepped`: the same 16-voxel spacing, with sampled flat caps and outward
  vertical risers inside those nine patches. The one-cell patch apron stays
  interpolated and its outside edge follows the Alpha polyline. It keeps mixed
  resolutions joined during promotion, demotion, and uneven upload arrival.

Draw masks keep the actual variable range for each column, plus a separate
range for each internal edge with risers. An edge between two coarse columns
is visible only while both columns are coarse. Detail publication, not CPU
completion, changes the mask. The mixed-resolution apron is not a general
weld between far geometry and the full-detail voxel silhouette; pay particular
attention to that handoff in a moving playtest. The experiment adds no
colliders or renderer-only plants.

The run summary reports refined patches, current/peak GPU **mesh payload**,
total submitted bytes, largest submission, and maximum wall time spent
building and submitting a patch. These are not VRAM, GPU execution time, or
Windows presentation intervals. The original modes keep up to nine refined patches. Relief keeps up to 16.
Each update can publish one refined mesh. At ranges over 4096 m, the renderer
can batch up to four coarse patches. Peak live payload does not
include driver-retained retired allocations or CPU staging. Report camera
coverage separately from collision stalls. Look at the worst frame and the
distribution of presentation gaps, not average FPS alone.

The native renderer regression uses the same GPU path to check a fixed
cliff-edge view across stepped/Alpha, Alpha/stepped, and eviction/return.
Focused GoogleTests check edge heights, winding, bounded movement of the
refinement window, and masking/restoring a riser when either facing column
publishes first. These are targeted checks, not a full visual or pacing signoff.

## Shared terrain controls

See [Terrain streaming and F3](STREAMING_PRESETS.md) for the current controls,
migration and measurements. The 0.7.1 settings below describe the original
captures.

### Historical controls

In the native world picker, **Q** cycles Terrain quality and **W** cycles
Terrain workers. Both apply to the world you open next; changing worker count
does not disturb a live world. **Esc** opens Render distance and Haze while
playing. These are Birch settings, not Mountain Vista settings.

### Birch 0.7.1

| Preset | Detail radius in columns | Unclipped column count | Automatic workers | Upload ceiling per pump | Scripted view distance |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standard | 4 | 81 | Up to 4 | 2 MiB | 450 m |
| High | 8 | 289 | Up to 8 | 4 MiB | 900 m |
| Ultra | 12 | 625 | Up to 16 | 8 MiB | 8,192 m |

A column is 64 voxels across, or about 21.3 m. The full mesh in a settled
Standard view typically ends 85 to 107 m along an axis, depending on where
the observer stands in their column. Terrain quality changes that coverage.
Render distance controls how far the scene extends. The demo's distant mesh defaults
to `fine` at every preset, with 5.33 m between samples in the refined patches
and 10.67 m elsewhere. Edges of a finite world and streaming delays can
reduce coverage.

CLI overrides include `--terrain-quality standard|high|ultra`,
`--detail-radius 2-8`, `--stream-workers 2-16`, `--upload-mib 1-8`,
`--view-distance 24-8192`, `--distant-lod alpha|fine|stepped|relief` and
`--haze normal|light|clear|off`.
The byte limits are ceilings, not allocations or estimates of total VRAM.

Coarse-to-detail transition faces draw only when one column is published in
full detail and the other is represented by a resident distant patch. Their
heights use the actual coarse surface endpoints and the neighboring world's
one-voxel ground samples. They are visual geometry only. Coarse geometry and
transition payload are recorded separately from detailed buffer payload in the
trace. Native performance was not measured on a physical Windows GPU for
these presets. Browser/Wasm execution must be verified separately.

## Original Dangerous Cavern 0.5.1 comparison with fine terrain

These are Windows Release Vulkan stills. Each pair uses the same observer,
camera, render distance and haze. On the marsh path, Gullrock is about
118 m away horizontally. The second view looks west from the Snowcap cabins.

| Standard | High |
| --- | --- |
| ![Gullrock appears as a triangular spike](images/dc-lod-gullrock-standard.png) | ![Gullrock retains its stripes, windows and lantern room](images/dc-lod-gullrock-high.png) |
| ![Snowcap's west ridge has a smooth white face](images/dc-lod-snowcap-standard.png) | ![The exposed rock and stepped ice return on the west ridge](images/dc-lod-snowcap-high.png) |

Reproduce from the repository root. Keep the preview name with its camera
because the player position controls column residency.

```powershell
$game = '.\build\windows-release\Release\dangerous_cavern.exe'
foreach ($quality in 'standard', 'high') {
    & $game --audio-off --distant-lod fine --terrain-quality $quality --frames 45 --still --cavern-preview gullrock-approach --view-distance 450 --haze normal --still-camera 353.5 39.7 330.5 237 57 347.66 32 --capture "gullrock-$quality.bmp"
    & $game --audio-off --distant-lod fine --terrain-quality $quality --frames 25 --still --cavern-preview snowcap --view-distance 1200 --haze light --still-camera 645.17 102.52 608.17 527.67 169 545.5 62 --capture "snowcap-$quality.bmp"
}
```

The marsh view loaded 81 detailed columns on Standard and 255 on High.
Detailed GPU mesh payload rose from 153 to 514 MiB. The distant mesh stayed
at 3,194,880 bytes in both captures. High extends full terrain residency,
so distant features beyond that window still lose detail. The regular
east-facing Snowcap preview looked similar across all three presets.

Brook 16 contains 25,018 packed plant roots. Reserving the maximum of 184 roots
in each of High's 441 retained columns previously exceeded the entity limit
before the valley loaded. The pack writer now checks the valley's declared
32,768-root ceiling, which also bounds the runtime reservation. Standard,
High and Ultra all loaded in these checks.

## Windows Release trail walk, December 15, 2026

DC 0.5.1, Birch 0.7.1, Brook 16, Windows x64 Vulkan, 4× MSAA, 24 logical
processors, Standard at 450 m, four terrain workers. The executable SHA-256
was `19F9D6A9A21EF85B0571E32B8A270074F268C66E6FD04926132D3BB7C950590C`.
The route ends at the cave approach. Both modes reached the same coordinates
on each run. There were zero collision stalls and at most eight pending jobs.

```powershell
$game = '.\build\windows-release\Release\dangerous_cavern.exe'
foreach ($run in '1-fine', '1-relief', '2-relief', '2-fine') {
    $mode = $run.Split('-')[1]
    & $game --profile artifacts/ridge-check-profile --frames 1 --terrain-quality standard --cavern-preview trail-walk --distant-lod $mode --audio-off --trace "artifacts/ridge-walk-$run.csv"
}
```

Figures below include ready frames after simulation tick 29. Frame times and
distant terrain work are in milliseconds. Peak mesh payload counts the
uncompressed vertices reported by Birch for the complete run.

| Run | Frame p95 | Frame p99 | Worst frame | Worst distant work | Peak distant mesh |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 fine | 1.70 | 3.72 | 17.19 | 1.25 | 3.44 MiB |
| 1 relief | 1.53 | 3.37 | 15.40 | 4.31 | 33.41 MiB |
| 2 relief | 2.23 | 4.25 | 12.18 | 5.87 | 33.41 MiB |
| 2 fine | 2.90 | 4.92 | 14.08 | 0.85 | 3.44 MiB |

The detailed terrain payload peaked at 244.22 MiB in both modes. Relief
increased total distant submissions from 4.31 to 166.56 MiB per walk. Its
largest update including loading took 8.67 ms across these runs. Individual
rebuilds cost more, especially on climbs. These offscreen samples do not
establish an interactive frame rate or a speedup. The recorded payload
excludes GPU packing, staging and driver overhead.
