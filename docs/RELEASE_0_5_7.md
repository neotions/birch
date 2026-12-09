# Birch 0.5.7: audit remediation, Phase 1

Status: in progress. This records the first verified fix, not a release.
The local Windows benchmark build retained its 0.5.6.3 version stamp.

## F-03: move minimap reads off the frame thread

A map refresh previously fetched a 64 × 64 navigation tile synchronously.
On packed terrain this could decode full columns while the frame waited.
The native launcher now uses one background read per mounted world at a time.
It keeps the last complete tile until its replacement is ready, discards a
result outside the player's new area after a teleport, and keeps objective
markers live on the render thread. The job reads the existing navigation
product, never exterior or collision data. The session joins the outstanding
read before releasing the provider. No arena, pack format, or streaming budget
changed.

## Local Windows evidence

Replay the same offscreen Mountain Vista flight before and after:

```powershell
build/windows-release/Release/world_playtest.exe --mountain-vista --vista-flight-benchmark --terrain-quality ultra --stream-workers 16 --view-distance 8192 --audio-off --profile <qa-profile> --trace <qa-trace.csv>
```

Both runs used Vulkan at 4× MSAA, reached tick 1080 at the same final position
(751.500, 112.347, 975.627 m), and recorded zero collision stalls. Ready-frame
results from one run per build:

| Main-thread metric | Before | After |
| --- | ---: | ---: |
| Maximum map update | 140.283 ms | 0.050 ms |
| Frame work p99 | 13.591 ms | 13.087 ms |
| Maximum frame work | 150.942 ms | 57.957 ms |
| Maximum distant LOD work | 48.257 ms | 52.572 ms |

All four `WorldMapObjectives.*` tests passed in Windows Release, including
the gated worker test that verifies old tile retention and stale-result rejection.
The traces are local QA artifacts. CPU-side frame timing is not GPU execution
time, and the benchmark is not a live desktop playtest.

## Next: F-04, distant LOD seams

The remaining large spike is separate. `DistantTerrain::detail_bridges()`
can miss the packed exterior projection at one-voxel edge coordinates and
fall back to full-column decode. Verify a fix against seam continuity and the
same flight route. Keep the map visible; hiding it would invalidate the route
comparison. GPU fence waits are another finding and are not fixed here.
