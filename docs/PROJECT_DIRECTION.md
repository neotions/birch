# Birch project direction and handoff

## The engine and its demos

Birch is the native engine. Fabric: The Tideline is its existing timed movement-course demo, not the engine itself. Native C++20 remains the choice: SDL3 GPU (Vulkan on Windows/Linux, Metal on macOS), Jolt physics, YAML data, Lua game rules. Windows x64 comes first. Keep hot loops and resource ownership in the engine rather than Lua. Use RAII, explicit ownership and tests for stale results rather than rewriting in Rust.

Three Roads is the separate Babylon browser playtest. It is useful for trying movement, scale, color and interaction before spending time on native implementation. Mini is the existing house only. Leave the web demo as a prototype, with plain controls, no product branding, a visible FPS readout and optional diagnostics. Preserve believable eye and tree height, walk and jump, and adjustable FOV. If browser reuse becomes valuable, try a single C++ chunk builder/mesher compiled to WebAssembly and compare its output with native fixtures. Babylon can render the result; porting the full graphics/physics stack is a separate decision.

## Native World target

1,024 × 1,024 horizontal voxels and 128 vertical voxels. Preserve voxel scale. Start at a signposted crossroads; inspecting a blade should reveal where that road goes. Paths connect 2–3 blended biomes (the browser prototype uses three), each with a landmark structure and two entities. Use three NPC roles across the world, with simple bounded behavior such as patrol, wait and notice; no need for a heavy AI system. Preserve a clear voxel look with subtly blended color and restrained shadows. Do not make dense forests or flashy UI a substitute for legible paths. Traversal should be satisfying on its own: walk, look, turn, jump and explore smoothly, even without a quest.

## What is in this branch

The native foundation has a bounded column-demand policy, stale request rejection, fixed-point coefficient-driven garden growth and a headless Jolt fixture that walks out of the crossroads, evicts its collider and returns. It checks exact growth parity against an always-loaded control. The fixture uses prebuilt terrain and drains demand synchronously in the test; it is not a shipping executor or rendered Windows demo. Fabric remains unchanged. Linux Release ran all 10 CTest suites successfully. Windows build/play and GPU frame pacing on this change need separate verification.

## Read in this order

1. [Native World design](NATIVE_WORLD_DESIGN.md): engine responsibilities, simulation programming philosophy, graphics settings, frame pacing and acceptance gates.
2. [Crossroads and garden](CROSSROADS_GARDEN.md): first rendered milestone and coefficient-table proof of concept.
3. [Native fixture](NATIVE_WORLD_PLAYTEST.md): source map and test commands.
4. [Terrain noise experiments](TERRAIN_NOISE.md): results, caveats and next research question.

## Next change

Make a small rendered native World scene without changing Fabric's default entry point. Keep the portable chunk builder and the worker/executor separate from per-column SDL/Jolt resource adoption. The existing `Renderer::set_world` repacks all terrain and waits for the GPU, so do not call it for streamed arrivals. First validate budgeted per-column commits, then repeat the same crossroads/garden route on Windows. Use known-input replays to compare collision, return-to-plot state, high-percentile frame times and visible hitches. Keep the wider 1,024 × 1,024 × 128 run as the next acceptance gate, not a claim about the current fixture.
