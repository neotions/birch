# Birch research notes: next engine work

Review baseline: PR #7 at `9ef6bb8`. These are research recommendations, not shipped features.

## 1. Chunk appearance and handoff

**First distinguish missing coverage, late rendering, and late collision.** The default camera far plane is [450 m](https://github.com/neotions/birch/blob/9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f/app/world_settings.hpp#L29); 64-cell columns at one-third metre and a ±2 prefetch ring give only about **43–64 m of fresh coverage** straight ahead, depending on player position inside the column. Warming the queue does not extend coverage. On a clear ridge, stop, wait for queues to drain and compare the same camera at 24/48/96/450 m. Tag holes, delayed detail and collision stalls separately.

Measure eligible → worker start → CPU result → upload/publish → collision-ready. Admission is near first; workers take older tickets first; four pending slots include staged work. Check whether a column is starved before build or waits for full upload/engine-thread adoption. Keep existing ready/radius/caps while measuring one cold and one independently validated warm route, plus a diagonal corner and deliberate U-turn. Track p99, long frames, coverage-hole duration, collision stalls and wasted speculation. Do not treat actual VRAM as a configured ceiling.

- **Coverage:** scene-matched distance fog can soften the transition, not extend the world. A separate bounded coarse terrain ring from the same height source would preserve far silhouettes without full meshes or Jolt. Overlap or stitch the boundary and keep visuals independent of movement. [Geometry clipmaps](https://hhoppe.com/proj/geomclipmap/) · [Epic HLOD](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-hierarchical-level-of-detail-in-unreal-engine).
- **Scheduling:** preserve required work; try ranking existing speculative demand by recent motion ahead of deliberately cautious road/quest hints. Measure wrong guesses before reserving any extra slots. [Predictive streaming and API design](Predictive-streaming.md).

### First coverage prototype: give each visible footprint one owner

Keep the coarse mesh until the renderer can actually draw the overlapping detail, not until the worker finishes or the upload starts. Switch ownership at [column publication](https://github.com/neotions/birch/blob/92e25f9f84095ce093d592869a99436e89b2e0f3/engine/src/column_runtime.cpp#L457-L489), which already follows the last upload slice and controls the [renderer draw gate](https://github.com/neotions/birch/blob/92e25f9f84095ce093d592869a99436e89b2e0f3/engine/src/render.cpp#L671-L675). When a detailed mesh is removed within the coarse coverage area, restore coarse coverage in the same frame. This is a render-only transition: the existing Jolt readiness gate stays authoritative. Check boundary stitching separately from footprint ownership.

Start at fixed Ember Ridge and Spruce Basin viewpoints, with a land-only height grid sampled every 16 voxels. One 64-cell column is 4 × 4 quads at that spacing; a 45 × 45 column square is at most 64,800 coarse triangles before culling or seam geometry. This is a geometry ceiling, not a performance result. Batch visible draw ranges rather than issuing a draw call for every tile. Leave the pond and vegetation out of the first test: the ground height at Birch Pond is the bed, not the water surface, and the grid can miss narrow roads.

Capture the same view with coarse coverage only, then with detail handoff. Force a visible column to remain staged across several frames, and remove it again while it is still in the coarse area. Neither event should expose sky through ground. Check the normal fogged view for seams and silhouette jumps, then log hole duration and presented frame intervals separately on a normal-speed sprint and U-turn.

## 2. Moving in water

Keep existing Jolt capsule and fixed step. Sample resident water over body depth, separate camera submersion, and enter/leave wade or swim with hysteresis. Use bounded rise/drag and ascend/descend; keep collision gating at unloaded seams. Start at Birch Pond, without fluids, waves changing collision, or drowning. Verify shallow entry, stable idle float, resurfacing, dry exit, steep-bank block and replay at 120 Hz. [Epic movement components](https://dev.epicgames.com/documentation/en-us/unreal-engine/movement-components-in-unreal-engine) · [Jolt architecture](https://github.com/jrouwe/JoltPhysics/blob/master/Docs/Architecture.md).

## 3. Day and night

Add an engine-owned world clock with deterministic phase; sample authored dawn, day, dusk and night curves for sun direction, sky, ambient and fog. No terrain rebuild and one main shadow light first. Review matched frames at four phases and walk the route in darkness before adding more physical atmosphere. Keep time suitable for batched elapsed-time simulation, without ticking every plant. [Epic sky atmosphere](https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine).

## 4. Weather

Make clear/overcast/rain a seed- and tick-driven regional state. Use bounded camera-local rain, fog/audio and wind as presentation. Do not make per-drop gameplay events; later publish a low-rate rain summary that plots can catch up from. Test replay parity, transitions, churn and particle overdraw. [Unity HDRP feature reference](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.high-definition/Documentation~/HDRP-Features.md).

## 5. Player attributes

Start with an engine-owned current/max health attribute and typed fixed-step effect events for a fictional game. Clamp bounds, define event order, emit depletion once, and test reset and persistence before adding more attributes. UI reads; a script submits an action through validated boundaries. Avoid a full ability framework. [Epic gameplay effects](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-effects-for-the-gameplay-ability-system-in-unreal-engine).

## 6. Optional image sharpening

Compare **AMD CAS sharpen-only** first; its standalone MIT code has a Vulkan sample and an offline image tool. CAS takes linear input or an appropriately configured conversion. **NVIDIA NVSharpen** (MIT, spatial and cross-vendor) is a useful second test, not DLSS, and its SDR contract is display-referred after tone mapping and OETF. Do not stack them or double-sharpen the NIS upscaler. Place the chosen optional pass on the scene after AA and before HUD text. Compare off/low with identical views and moving edges, note halos and GPU cost, and keep a safe no-op on unsupported backends. Sharpening is not AA and can amplify seams. [AMD CAS source](https://github.com/GPUOpen-Effects/FidelityFX-CAS) · [AMD color contract](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/contrast-adaptive-sharpening/) · [NVIDIA NIS source and placement](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling#pipeline-placement).
