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
