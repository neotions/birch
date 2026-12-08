# Birch research: evidence and open work

- **Performance now:** maintain frame-stage traces and remove synchronous
  minimap refresh stalls before tuning upload queues. [Windows evidence and audit](../docs/RELEASE_0_5_6_1.md#independent-review)
- **World/storage:** [World research](../docs/BIRCH_WORLD_RESEARCH.md) compares
  candidate layouts; the native demo now uses versioned packs, but that does
  not settle future durable writes or interchange.
- **Network next:** 0.6 is research, not a playable feature. Start with
  server ownership, two clients, a single seat and a stale command from a
  prior ride. [Current direction](../docs/PROJECT_DIRECTION.md#what-to-improve-next)
- **Other experiments:** [predictive streaming](Predictive-streaming.md),
  [movement slide](../docs/BIRCH_MOVEMENT_SLIDE_RESEARCH.md),
  [mob AI research](../docs/BIRCH_0_5_3_MOB_AI_RESEARCH.md) and the
  [frame manuscript](../docs/ANATOMY_OF_A_BIRCH_FRAME.md). Conclusions apply
  to their test workloads, not all builds.

## Archive: early engine research notes

The notes below preserve the original tradeoffs, dimensions and unimplemented
proposals. Some features discussed as future work (water, weather, attributes)
later entered native play; refer to the [release index](../docs/DOCS_INDEX.md).
Do not use old distances or feature labels as the current contract.

## 1. Chunk appearance and handoff

**First distinguish missing coverage, late rendering, and late collision.** The default camera far plane is [450 m](https://github.com/neotions/birch/blob/9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f/app/world_settings.hpp#L29); 64-cell columns at one-third metre and a ±2 prefetch ring give only about **43–64 m of fresh coverage** straight ahead, depending on player position inside the column. Warming the queue does not extend coverage. On a clear ridge, stop, wait for queues to drain and compare the same camera at 24/48/96/450 m. Tag holes, delayed detail and collision stalls separately.

Measure eligible → worker start → CPU result → upload/publish → collision-ready. Admission is near first; workers take older tickets first; four pending slots include staged work. Check whether a column is starved before build or waits for full upload/engine-thread adoption. Keep existing ready/radius/caps while measuring one cold and one independently validated warm route, plus a diagonal corner and deliberate U-turn. Track p99, long frames, coverage-hole duration, collision stalls and wasted speculation. Do not treat actual VRAM as a configured ceiling.

- **Coverage:** scene-matched distance fog can soften the transition, not extend the world. A separate bounded coarse terrain ring from the same height source would preserve far silhouettes without full meshes or Jolt. Overlap or stitch the boundary and keep visuals independent of movement. [Geometry clipmaps](https://hhoppe.com/proj/geomclipmap/) · [Epic HLOD](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-hierarchical-level-of-detail-in-unreal-engine).
- **Scheduling:** preserve required work; try ranking existing speculative demand by recent motion ahead of deliberately cautious road/quest hints. Measure wrong guesses before reserving any extra slots. [Predictive streaming and API design](Predictive-streaming.md).

### Alpha prototype: one drawable owner per footprint

Peaceful and XTREME use a pooled window of coarse ground patches. The render distance changes the view and this visual-only window; Mini stays four columns. The nearby voxel, Jolt and simulation windows are unchanged. Each 8 × 8 column patch shares a 32-voxel lattice and packs contiguous drawable column ranges in one GPU buffer. The 2,048 m limit holds at most 625 patches (about 36.6 MiB of vertex payload before driver overhead); admission is nearest-first, with at most one ~60 KiB upload and eight retirements per frame. Height/color come from the same world definition, including pond surface rather than bed. The coarse rendering does not include far trees, paths or structures.

The proxy stays drawable while detail is queued, CPU complete or staged. [Column publication](../engine/src/column_runtime.cpp) is the draw-ownership switch. The final upload precedes publication and the old range becomes drawable again when detail is removed. The handoff is unit tested; it does not make a 32-voxel surface an exact edge match for one-voxel terrain. Stitching, vegetation silhouettes, and displayed-frame pacing on a sprint route still need validation.

For fixed Windows Vulkan captures, compare `world_playtest --ridge-view --view-distance 450 --near-only --frames 240 --capture near.bmp` with the same command without `--near-only`. Compare 24 and 450 m at the same view to verify the setting. The reported `max_distant_ms` is CPU work and submission, not GPU/display time.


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
