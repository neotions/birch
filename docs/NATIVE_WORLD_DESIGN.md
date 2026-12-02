# Birch native chunk streaming

## Decision

Build the production chunk streamer in **native Birch**, with fixed-size chunks, deterministic generation and a small, bounded worker queue. The Babylon demo is a lightweight playtest for scale, movement, biome transitions and sign interactions. Carry over useful fixtures and lessons rather than building a second engine. First prove streaming in a small native scene, then turn on the full **1,024 × 1,024 × 128** voxel world without changing voxel or player scale.

Native Birch uses C++20, SDL3, Jolt and Lua. Windows PC is the primary target, macOS is secondary and Linux is useful for testing. World has its own launcher alongside the Fabric course. The Babylon reference has a house demo. Both the native and WebAssembly editions of Birch Mini use the full World's crossroads column. Keep the existing terrain generator as the reference for noise experiments so comparisons can hold the chunking, camera and walk route constant.

## Crossroads and elevation

The full World should show its relief from the crossroads. Keep the house, garden, signpost, and birch on the shared Mini plaza at elevation 32. A shoulder rises beyond the plaza within the ordinary streaming radius, with the route entrance still visible from the signpost.

- **Birchwood** rises onto a wooded terrace. The forester's lodge sits on a level landing at elevation 70.
- **Alderfen** descends between enclosing slopes. Reedwater Station anchors the low ground at elevation 22. The pond spur from the main road reaches a shore at elevation 32, above the 20-voxel basin.
- **Ember Ridge** makes the biggest climb. Cairnwatch sits on an open shoulder at elevation 86, with higher rock above it and a view down the route just walked.

Keep road heights in the authored waypoints. Grade a passable strip across the road width and limit steps to one voxel on the traveled surface. Give bends and structures level landings so the player can stop and look around. Keep the sharper slopes outside these strips. Verify the first view from the plaza, ascent to Cairnwatch, descent into Alderfen, and approach along the pond shore in the native tour.

## Programming philosophy for world simulation

**Model change as data, evaluate it in batches, and preserve the order of events that change the world.** This is a Birch engine principle, not just a plant mechanic. Keep persistent world state, active simulation and rendering independent. A chunk leaving view should not decide whether its plants age or its water flows.

- **Represent shared rules once.** Store growth curves as small coefficient tables per species. Keep age, water exposure and other per-plant state in contiguous arrays. Evaluate the same rule over batches instead of giving every plant its own update loop. Use a matrix operation when inputs genuinely share a basis; use a simple row-wise kernel when they do not.

- **Jump ahead when the model allows it.** Use simulation time, not render frames. For independent growth, evaluate directly from elapsed time and stored conditions. If a plot’s moisture changes, settle growth to the time of that change before applying new conditions. Only use catch-up when it preserves the intended result.

- **Keep causal events ordered.** Seeds spreading, plants consuming shared water and animals eating crops can affect later outcomes. Process those events in timestamp order with a stable tie-breaker. Batch independent work between events without changing gameplay outcomes.

- **Make acceleration optional.** Start with a clear CPU reference. Try CPU SIMD or GPU compute only for sufficiently large batches after measuring end-to-end cost, including transfers and time taken away from rendering. Verify that faster paths preserve gameplay thresholds and event order; visuals can tolerate more approximation.

**First test:** Water half a garden. Run one copy with the garden loaded throughout and a second with it unloaded until the end. Compare plant stages and ordered gameplay events at the same simulation time. A mismatch means streaming has changed the simulation, or the catch-up rule is missing a dependency.

## Graphics controls and smooth frame pacing

**Make smooth motion a core requirement and let players choose what their hardware spends time on.** High FPS matters, but a high average does not excuse hitches or uneven frame pacing. Judge performance on a repeatable route on the target PC. Show FPS and a frame-time graph in diagnostics, and use p95, p99 and worst-frame time to catch spikes from streaming, uploads or shader work.

Offer presets as starting points, with individual overrides for settings that actually trade visual quality for performance. Over time, expose render scale, view distance, shadows, effects and foliage density where supported, plus frame-rate cap and VSync as separate controls. Make it clear what a setting changes. Lowering visual quality should not change collision, the world clock or simulation outcomes. Keep render distance separate from the distance needed for safe movement.

For the first native playtest, wire the settings we need to measure the crossroads walk and expose the frame-time diagnostics. Build the broader menu as the rendering options mature.

## The established approach

[Godot Voxel Tools](https://voxel-tools.readthedocs.io/en/latest/overview/) separates a fixed grid for blocky terrain from an octree for long-distance terrain at multiple resolutions. Its [worker design](https://voxel-tools.readthedocs.io/en/latest/development/#threads) prioritizes work near the viewer. Its [performance notes](https://voxel-tools.readthedocs.io/en/latest/performance/) show why background meshing alone is insufficient: committing or retiring meshes and colliders can still stall the frame. Birch should borrow the fixed grid, near-first scheduling and budgeted commits. Add distance LOD only if measured sightline or draw costs justify it.

Use exposed-face meshing first. [Lysenko’s meshing comparison](https://0fps.net/2012/06/30/meshing-in-a-minecraft-game/) motivates greedy merging when face counts matter. In Birch, merging depends on material, lighting and biome tint compatibility; benchmark it after the fixed-grid version works. Defer compression, disk caching, arbitrary voxel edits and networking.

## The units of work

Start with **32 × 32 horizontal columns**, each covering the 128-voxel height. Get the scheduling and addressing simple first. If a column is too expensive to upload or build in one job, split its mesh into 32-voxel-high slabs while keeping horizontal residency decisions unchanged. Compare 16- and 32-voxel footprints on the same route before committing to either.

| Starting parameter | Value | Purpose |
| --- | --- | --- |
| Play-ready radius | 2 columns | Terrain, mesh and collision near the player |
| Prefetch target radius | 4 columns | Prepare the next ring; nearest work wins |
| Retain radius | 5 columns | Avoid churn when the player reverses at a boundary |
| CPU build workers | 2 initially | Leave headroom for the game and render threads |

Radii are square, clipped to world bounds. They are test inputs, not promises. The full grid has 1,024 columns and would consume 128 MiB with one dense material byte per voxel. An interior prefetch square covers 81 columns, about 10.1 MiB for material bytes alone; up to 121 retained columns would be about 15.1 MiB. These figures are illustrative: native MaterialId is 16-bit, so the raw dense payload would be twice those sizes wherever storage is mixed. Uniform chunks need no cell array. The estimates exclude meshes, Jolt, build scratch, pending results and GPU resources. Track those separately and cap resident bytes and pending bytes as well as queue length. Render ready prefetch chunks under the same budget if they improve sightlines; keep collision installation focused on the play-ready ring.

## Module boundaries and ownership

These names describe proposed responsibilities, not existing source files. Follow the repository’s naming and testing conventions when implementing them.

- **WorldDefinition** owns seed, bounds, generator version and authored world coordinates for roads, structures, signs and spawn anchors. A road is defined once, not independently in every chunk.

- **ChunkBuilder** takes a coordinate and immutable world definition and produces CPU data: material samples, mesh buffers and a collision input. It has no SDL or Jolt handles. Use deterministic absolute-coordinate sampling, with a small border around the chunk when needed by face culling, tint or shadows. Choose the border size from the largest sampling footprint, including corner neighbors. A tree or structure crossing a boundary must be discoverable by both builders even when only one chunk is loaded.

- **ChunkStreamer** owns the desired set, priorities, job tokens and residency transitions. Its policy can be tested with a fake executor and fake clock. It asks for work and receives results; it does not generate voxels, call graphics APIs or own NPC simulation.

- **ChunkRuntime** is the engine-thread adapter that installs and retires render and physics resources. It commits at defined safe points. A GPU buffer may leave the visible list immediately, but its destruction must respect in-flight rendering. The World scene supplies an observer position, drives updates and reads diagnostics.

```text
Player position → residency policy → bounded build queue
                                          ↓
                                CPU workers build chunks
                                          ↓
                  valid results → budgeted render / physics commits
```

Use value types for coordinates and job tokens, RAII for resource ownership, and move owned buffers back from workers. Keep live records on one owning thread; immutable inputs can be shared. A result is accepted only if its per-chunk token still matches the request and the world instance/version is current. If a chunk is evicted and requested again, a late result from its previous request must be dropped. Comments should explain those rules, the border contract and GPU lifetimes, rather than narrating obvious loops. This is where C++ needs discipline that Rust would enforce in more places; a rewrite is not needed to make the ownership model clear.

## A chunk’s lifetime

1. On crossing a column boundary, compute the desired set. Queue missing play-ready columns before prefetch columns, breaking ties by distance and then coordinate. Deduplicate by key and keep only current demand queued. On a reset or teleport, invalidate obsolete work rather than waiting behind it.

2. Workers generate and mesh off-thread. Keep the queue and completed-but-uncommitted buffers bounded so a burst of work cannot grow memory indefinitely. Record build time by stage.

3. On the game thread, validate each completed result and commit within a time budget plus upload-byte and collider-count caps. Measure actual commit time; a single expensive upload can exceed a time budget, which is a signal to split the work. Retire old resources with a budget too. Prioritize physics readiness in the player’s path.

4. Keep the player on collision-ready terrain. Gate initial spawn until the spawn area is ready. If streaming falls behind, stop movement at the unloaded edge rather than treating it as air; surface the miss in diagnostics. Keep nearby residents during a reversal and evict outside the retention ring. Store NPC identity and lightweight state separately from mesh residency so a round trip does not duplicate or reset NPCs unintentionally.

## Implementation and acceptance

1. **Extract the policy and contracts.** Add grid math, a deterministic fake executor, and tests for duplicate requests, world bounds, rapid reversals, out-of-order completion, stale result rejection and reset. Verify neighboring chunks generated in opposite orders produce matching border samples and no internal boundary faces. Use a known synthetic solid pair for the face test.

2. **Connect a real native fixture.** Use a small voxel scene first. Wire the worker queue to Birch’s native render and Jolt boundaries. Put a road, biome blend, sign and NPC by a four-column corner. Walk out past the retention ring and back. The road and walking surface must stay continuous, the sign must point to the same place, and the NPC must retain its identity. Exercise both a cardinal crossing and a diagonal one, plus a teleport and deliberately slow worker.

3. **Run at the full extent on Windows.** Replay the same input trace with cold and warm state. An interior shift of a radius-four square adds 9 desired columns on one axis, or 17 when both axes change together. Those are demand counts, not measured frame costs. Compare against the native fixture with streaming work idle. Record p95, p99 and worst frame time, queue high-water mark, build/mesh/commit time, CPU/GPU residency, and collision-not-ready stalls. Keep the FPS counter, but use frame-time traces to catch a single hitch. Start with a 60 FPS goal on the target PC (16.7 ms per frame) and an initial 2 ms soft cap for streamer commits. Tune only from Windows measurements.

**Done for the first pass:** The full world is traversable without falling through unfinished terrain; the crossing tests pass; memory does not grow on repeated out-and-back runs; and the frame-time trace shows whether the budget holds. If it misses, inspect the slow stage before adding LOD, more threads or a more complicated cache. Keep the current browser demo unchanged.

## Follow-up experiment: predictive chunk streaming

**Status: proposed, not implemented.** Current Birch already starts work beyond the play-ready radius. The streamer builds a square of desired columns around the observer, requests play-ready work before prefetch work, and sorts by distance and coordinate. It does not use movement direction or an expected destination. The runtime already separates background construction from engine-thread publication and collider installation. The new idea is to improve what gets into that pipeline early, not to replace the pipeline. See [the current scheduling policy](../engine/src/chunk_streamer.cpp) and [column runtime](../engine/src/column_runtime.cpp).

### Start with velocity, not quests

1. Keep the existing near-first order for required work. Within the existing prefetch ring, give a bounded bonus to columns that intersect a short forward projection of recent horizontal player movement. Use movement, not camera aim. A stationary player, weak signal, or sudden turn should fall back to current distance ordering. Stable coordinate tie-breaks keep the policy testable.
2. Choose the look-ahead horizon from observed request-to-collision-ready time and sprint speed, then clamp it. Start by reordering existing demand, with no new resident columns or memory cap. Only experiment with a small number of additional speculative columns if the reorder alone is demonstrably too late.
3. Later, test road or waypoint hints separately. A known quest destination can raise confidence in one branch of a fork, but is not an instruction to load the whole route. Blend the hint with physical motion; let it lose quickly when the player takes another road. Do not tie prediction to simulation correctness or game progression.

### Open design question: game-facing cache hints

A game built on Birch might submit advisory cache or prefetch hints at meaningful gameplay moments. A quest can suggest the next area, a scripted traversal can suggest a corridor, or a transition can suggest a destination. The engine owns scheduling, residency, eviction, and budgets; game code signals likely demand rather than commanding a load or pinning contents. Under pressure a hint may be ignored, and removing one must not change gameplay correctness. A target region, optional direction, confidence, and expiry are examples to explore, not an API contract. Do not choose vector versus region versus route, expose a global cache-control API, or implement it yet. Try the small terrain experiment first; generalize only if another real engine subsystem needs the same contract.

### Correctness and budget

- Keep policy in the scheduler. Feed it a small snapshot of movement and optional route hints; do not leak quest logic into the world generator, renderer, or Jolt. Worker jobs still use the same deterministic build steps and return owned results. The resulting terrain must match regardless of what was predicted.
- Speculation must not delay genuinely urgent work. Keep bounded pending bytes and admission slots, preserve collision-ready movement gating, and limit engine-thread adoption per frame. If adding extra speculative jobs, reserve capacity for newly urgent work, and drop queued low-confidence work on turns and teleports. Let already-running work finish or use cooperative cancellation at safe boundaries; reject stale results by ticket before adoption. Count abandoned work rather than hiding it.
- Budget worker work and adoption separately. If construction finishes on time but engine-thread upload, collider installation, or retirement is causing spikes, fix that bottleneck instead of adding more prefetch.

### Prove it helps

- Put the policy behind a development toggle and compare it off versus on with the same Windows GPU, build settings, seed, render distance, and input trace. Include a straight sprint, an Ember Ridge circuit, an unexpected fork or U-turn, a diagonal column corner, and a teleport or reset. Compare cold runs separately from repeat runs. Check each run's simulated ticks and actual eviction/return markers so a replay cannot appear faster by doing less.
- Track request-to-collision-ready latency, collision stalls, p95/p99, worst frame time, and counts above one and two target frame intervals. Also record peak process RAM, GPU residency, and speculative bytes/builds that were used, late, or discarded. Split commit time into collection/retire, collision installation, upload submission, and publication. CPU upload submission is not GPU execution. In the current native CSV, align a commit on row n with the subsequent frame interval on row n+1; it can also include draw, pacing wait, and other work.
- Add targeted GoogleTests for fallback at rest, directional ranking, an abrupt reversal, budget saturation, and stale results after reset. Accept the change only if it improves readiness or measured hitches without adding stalls, weakening collision correctness, or breaking the memory and frame budgets. Leave route or quest hints out unless the simple version earns its keep. No map-size or content changes belong in this experiment.
