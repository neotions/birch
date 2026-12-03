# Native distant terrain experiment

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

- `alpha` (default): the stock 32-voxel interpolated geometry.
- `fine`: 16-voxel interpolated geometry within one patch of the observer's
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
Windows presentation intervals. There is at most one upload or replacement per
update and never more than nine live refinements. Peak live payload does not
include driver-retained retired allocations or CPU staging. Report camera
coverage separately from collision stalls. Look at the worst frame and the
distribution of presentation gaps, not average FPS alone.

The native renderer regression uses the same GPU path to check a fixed
cliff-edge view across stepped/Alpha, Alpha/stepped, and eviction/return.
Focused GoogleTests check edge heights, winding, bounded movement of the
refinement window, and masking/restoring a riser when either facing column
publishes first. These are targeted checks, not a full visual or pacing signoff.

## Shared terrain controls

In the native world picker, **Q** cycles Terrain quality and **W** cycles
Terrain workers. Both apply to the world you open next; changing worker count
does not disturb a live world. **Esc** opens Render distance and Haze while
playing. These are Birch settings, not Mountain Vista settings.

| Preset | Detailed demand radius | Stationary unclipped column count | Workers | Upload ceiling per pump | Distant range |
| --- | ---: | ---: | --- | ---: | ---: |
| Standard | 2 | 25 | 2 | 512 KiB | 450 m |
| High | 4 | 81 | Up to 4 | 2 MiB | 900 m |
| Ultra | 6 | 169 | Half the logical cores, 2–16 | 4 MiB | 1,600 m |

High and Ultra also select stepped distance meshes and lighter haze. A world
edge can reduce visible coverage, and Mini cannot exceed its four authored
columns. Settings are independent from collision-ready radius; changing the
visual limits does not create extra collision obligations. The worker pool
handles column sampling, meshing and vertex packing; the owner thread still
controls GPU submissions, publication and Jolt installation.

CLI overrides: `--terrain-quality standard|high|ultra`, `--detail-radius 2-8`,
`--stream-workers 2-16`, `--upload-mib 1-8`, `--view-distance 24-2048`,
`--distant-lod alpha|fine|stepped`, and `--haze normal|light|clear|off`.
The byte limits are ceilings, not allocations or estimates of total VRAM.

Coarse-to-detail transition faces draw only when one column is published in
full detail and the other is represented by a resident distant patch. Their
heights use the actual coarse surface endpoints and the neighboring world's
one-voxel ground samples. They are visual geometry only. Coarse geometry and
transition payload are recorded separately from detailed buffer payload in the
trace. Native performance was not measured on a physical Windows GPU for
these presets; browser/Wasm execution must be verified separately.
