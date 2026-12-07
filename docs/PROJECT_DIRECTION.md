# Birch project direction and handoff

The current milestone is [Birch 0.4.4.1-alpha](RELEASE_0_4_4.md), with built-in player UI and the Laboratory Environment room.

## The engine and its demos

Birch is the native engine. Fabric: The Tideline is its existing timed movement-course demo, not the engine itself. Native C++20 remains the choice: SDL3 GPU (Vulkan on Windows/Linux, Metal on macOS), Jolt physics, YAML data, Lua game rules. Windows x64 comes first. Keep hot loops and resource ownership in the engine rather than Lua. Use RAII, explicit ownership and tests for stale results rather than rewriting in Rust.

Three Roads is the separate Babylon browser reference for movement, scale, color and interaction. Native Mini opens the same four spawn-area columns as the full World, with the Cove house, birch, signpost, and garden. Keep the controls plain, with a visible FPS readout and optional diagnostics. Preserve believable eye and tree height, walk and jump, and adjustable FOV. The [WebAssembly build](WEB_WORLD.md) compiles the current World and Mini simulation, including Jolt and the column workers, with a WebGL 2 presentation.

## Native World target

Peaceful Realm spans 8,192 x 8,192 x 256 voxels, at one-third meter per voxel. The signposted crossroads, house, birch and garden stay at its center. Roads connect Birchwood, Alderfen, Ember Ridge and the new Spruce Basin. Birch Pond has a wading shelf, a 30-voxel-deep basin and two walk-out banks. NPCs use patrol, wait and notice roles; preserve the humanoid silhouettes. Wild plants belong out in the terrain, not in the crop simulation. Keep the clear voxel look, subtly blended color, legible paths and smooth traversal. See the [expansion notes](WORLD_EXPANSION.md) for the design and test boundary.


## Game-world identity

Everything in Birch's game world is an entity. A plant is not a decorative voxel
or a renderer-only instance. The worker emits one stable root identity per plant;
the owning column supplies short-lived registry handles as it streams. Tree and
wildflower voxels are the visual (and, for trunks, collision) representation of
those entities, not independent plants. Garden crops retain handles and batched
growth when their terrain is unloaded. Identity does not require a per-frame
tick, an individual GPU draw, or an object permanently loaded into RAM.

## Playtest modes

The launcher opens a realm picker. Peaceful Realm is the authored World. Mini clips it to the four spawn columns. XTREME Mode generates a separate, fixed-seed surface spanning 65,536 × 65,536 × 512 voxels. Its terrain definition is fixed at load time and supplies columns to the same workers. Escape opens custom resolution, FOV and CSV trace controls. [Developer wiki](../wiki/Home.md)

## What is in this branch

The `world_playtest` launcher uses a deterministic CPU column builder and bounded workers. The engine thread adopts GPU geometry and Jolt colliders incrementally. The garden advances on the simulation clock independently of terrain residency. A headless test uses the live builder, streamer, motor, and garden to exercise eviction and catch-up. See [the native playtest](NATIVE_WORLD_PLAYTEST.md) for launch and verification commands.

## Read in this order

1. [Native World design](NATIVE_WORLD_DESIGN.md): engine responsibilities, simulation programming philosophy, graphics settings, frame pacing and acceptance gates.
2. [Crossroads and garden](CROSSROADS_GARDEN.md): first rendered milestone and coefficient-table proof of concept.
3. [Native fixture](NATIVE_WORLD_PLAYTEST.md): source map and test commands.
4. [Terrain noise experiments](TERRAIN_NOISE.md): results, caveats and next research question.

## Next change

Future expansion should add separately designed areas. Keep the current starter routes and their distances intact. The outer terrain can be trimmed independently.

Keep using the Windows replays to isolate frame-time spikes by stage. Tune the measured bottleneck before adding LOD or more workers. The Windows MSVC Release preset now has a local verification record. Keep the Debug and hands-on Windows checks open. [Platform verification](CROSS_PLATFORM.md)
