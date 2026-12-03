# Architecture and development philosophy

## The play experience

Birch is a Windows-first C++20 voxel engine. The browser compiles shared portable C++ as WebAssembly; its presentation is an adapter, not a second engine. Fabric remains a separate native movement fixture.

Aim for a cozy place worth wandering around. Keep readable voxel silhouettes, visible steps in the landscape, and the recognizable block-built humanoids. The grid may show where it communicates material or construction. Repetitive lines on every face, actual cracks, alias crawl and abrupt terrain appearance are defects to distinguish, not a reason to smooth away the voxels. Prefer a restrained translucent card for interaction prompts and independent graphics controls over one opaque quality mode. Smooth frame pacing and responsive movement matter more than average FPS.

## Boundaries we review against

| Component | Owns | Must not own |
| --- | --- | --- |
| World definition | Seed, data-driven terrain, landmark layout and content placement | Streaming queue, physics handles or draw state |
| Streaming policy | Current demand, readiness priority, eviction and tickets | Game quest logic, mesh creation or GPU/Jolt handles |
| Workers | Deterministic CPU sampling and building owned results | Live engine or render state |
| Engine thread | Accept current results and budget meshes/collider adoption | Blocking the frame on speculative work |
| Fixed-step simulation | Ordered events, character state and coefficient-driven changes | Camera bob, screen metrics or presentation-only settings |
| Presentation | Camera, shadows, sky, UI and user-selectable graphics tradeoffs | Changing what is safe to walk on or mutating simulation because quality changed |

**Everything in the game world is an entity.** In particular, wildflowers, trees
and crops have identity even if drawn as voxels or processed in batches. A rooted
plant has one owner at its absolute root, regardless of how many terrain columns
its canopy touches. Runtime handles are residency-scoped for wild plants; the
stable root identifies the plant across reloads. Garden growth stays batched.
Terrain cells and triangles are representations, not extra plant entities.

Use compact data and batch independent work. Elapsed-time catch-up is appropriate only when it matches continuously loaded simulation; order causally significant events, and use CPU reference behavior first. Show what is being simulated in diagnostics without moving simulation ownership to the HUD. Road or quest hints, if introduced, are advisory: the engine may ignore them.

Prefer small, readable modules. Comments should explain invariants, units and lifetime rules. Keep tests close to the change; use focused GoogleTest through CTest plus a short run at the actual entry point. Report null capability and blocked platforms rather than guessing hardware or implying passing CI. Distinguish CPU submission time, GPU execution time, process memory, engine-accounted payloads and GPU resource estimates.

## Review record

[PR #7 review and wiki audit](Review-7-and-wiki-audit.md) applies these principles to the initial realm picker and stair traversal changes. [Project direction](../docs/PROJECT_DIRECTION.md) remains the handoff entry point.
