# World generation and streaming

The game supplies a world definition. Native Birch Demo mounts a
`.birchpack` for each picker choice above that definition. The pack represents
an immutable terrain baseline, not a serialized game or a save file. Complete
packs reject missing required data. Mini and XTREME are intentionally sparse:
Mini constrains playable bounds; XTREME uses its deterministic recipe beyond
the baked area. [Pack recipes](../games/birch_demo/world_packs.hpp)

One column spans 64 by 64 horizontal voxel cells (about 21.33 m per side).
The scheduler follows a column-aligned observer and separates urgent collision
demand, prefetch demand and retention. Worker outputs are ticketed; the owner
thread incrementally installs graphics and physics resources. Eviction frees
resident resources, not entity identity or authored world data. Don't infer
how much detail is ready from the render-distance slider.

Terrain has different consumers. A navigation map, the outside silhouette,
and a ray or physics query have different fidelity and ownership contracts.
For example, a Lab roof can belong in the outside silhouette without hiding
the basin on a navigation map. [Terrain views](../engine/include/birch/terrain_views.hpp)
and the [current architecture](../docs/ARCHITECTURE.md) describe the split.

For candidate format and scheduling changes, see
[World research](../docs/BIRCH_WORLD_RESEARCH.md) and
[predictive streaming](Predictive-streaming.md). These are proposals, not settings.
