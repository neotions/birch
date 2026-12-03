# World generation and streaming

Peaceful Realm spans 8,192 × 8,192 × 256 voxels. Its authored roads lead from the crossroads to Birchwood, Alderfen, Ember Ridge and Spruce Basin. Mini uses the same terrain definition at the same one-third-metre scale. Both use a simulation clock for NPCs and the garden, so leaving the area preserves plant growth and actor identity.

XTREME spans 65,536 × 65,536 × 512 voxels (about 21.85 km on each side). Selecting the mode generates a fixed-seed 257 × 257 grid of control heights for the entire map. Each 256-cell interval smoothly interpolates the neighboring heights. The complete grid occupies about 129 KiB. It stays immutable throughout the session. Reopening the mode reproduces the same terrain. The test workload is terrain, with its own central spawn.

```mermaid
flowchart LR
    D[World definition] --> W[CPU column workers]
    P[Player position] --> S[Residency policy]
    S --> W
    W --> E[Engine thread]
    E --> G[GPU meshes]
    E --> J[Jolt collision]
```

All modes stream 64 × 64 columns through the same worker queue. XTREME reserves up to 24 MiB per pending column, with ceilings of 384 MiB for resident CPU payloads and 256 MiB for GPU payloads. Worker count, radii and per-frame upload caps match Peaceful Realm. Eviction releases local voxel, mesh and collider data. Returning to an area rebuilds those resources from the original terrain definition. A trace measures loading and presenting nearby columns. [Historical native design](../docs/NATIVE_WORLD_DESIGN.md) uses early prototype dimensions. [Current playtest guide](../docs/NATIVE_WORLD_PLAYTEST.md) records current settings and evidence. [Coverage and future work](Research-next.md#1-chunk-appearance-and-handoff).
