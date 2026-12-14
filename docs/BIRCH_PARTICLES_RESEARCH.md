# Birch particles API research

## Implemented subset on 2026-12-14

[The opt-in CPU burst sampler](../engine/include/birch/particles.hpp) is available
to games. BitTitan uses it for Titan detonation sparks. The game owns the kill,
seed, world origin, simulation age in seconds, drawing and expiry. Call
`birch::sample_burst` with an immutable `ParticleBurst` and caller-owned output.
It writes up to the smallest of the requested count, span size and 512. Read
only the returned `written` prefix. The remaining live count is `dropped`.
Invalid inputs and ages outside the half-open lifetime return zero samples.
Reusing the seed and age preserves the prefix across different budgets.
The sampler retains no handles and changes no gameplay or shared save format.

The original research below describes a broader proposal. Continuous emitters,
GPU instancing and a common rendering pass remain open. The byte counts are
estimates. Run `Particles.SeededGravityExpiryAndCallerBudget` in
`animation_tests` to verify the implemented subset.

## Pass 1: Baseline and options

Birch already renders liquid flecks (a capped animated path in
`engine/src/liquid_flow.hpp`), projectile cores and glow
(`app/projectile_visual.hpp`), and Cavern's ward and spore cues. These are
specialized draw paths, not a common emission API. Existing projectile impact
callbacks receive the resolved `PointHit`, including the point and a voxel
normal when available. A callback also runs on expiry, so check status:
target or blocked is an impact, clear/invalid/unavailable/outside is not.
`EntityHitConfirmed` carries damage and identities, not a contact position.

- **Expand CPU quads into existing draws:** easiest reference and small-count
  fallback. No new simulation backend, but every rendered quad adds six
  vertices to the dynamic upload and shares the one-million-vertex limit.
- **CPU emit/sample, GPU instanced quads:** same event and emitter contract;
  upload one compact record per visible particle, not six full vertices.
  Instancing needs a small native pipeline change, not a compute scheduler.
- **GPU simulation and indirect draws:** well suited to larger workloads,
  but needs buffer ownership, compaction, dispatch and per-backend testing.
  [Wicked Engine's implementation](https://wickedengine.net/category/devblog/2017/11/07/gpu-based-particle-simulation/index.html)
  uses alive/dead lists and compute-written indirect draw arguments.
  [SDL's GPU API](https://github.com/libsdl-org/SDL/blob/main/include/SDL3/SDL_gpu.h)
  exposes those primitives; availability does not establish a Birch win.

## Pass 2: Challenge the design

Birch's `DrawVertex` is 40 bytes. For 2,048 visible particles, expanded
quads are 480 KiB/frame (29.5 MB/s at 60 fps), expanded voxel cubes are
2.81 MiB/frame, and an illustrative 32-byte instance is 64 KiB/frame.
These count payload only, not CPU copies, driver overhead or GPU time.
Instancing is a better default than cube-per-particle meshes. A square
billboard can still look like a voxel spark.

Fewer uploaded bytes do not fix fill cost. Large overlapping translucent
puffs can cost more than many distant motes at the same particle count.
Birch's translucent pass depth-tests without writing depth; it draws actor
effects before transparent terrain and other effects after. Neither layer
alone resolves arbitrary crossings through water. Start with depth-tested,
back-to-front straight-alpha quads within explicit presentation layers,
deterministic tie order, and no special intersections with water in v1.
Test that sparks behind stone do not show through, and compare views past
water in both directions before migrating liquid flecks. Consider
[weighted blended transparency](https://jcgt.org/published/0002/02/09/) only
if real effects show unacceptable artifacts; it is an approximation and
requires extra render work.

[Niagara's scalability guidance](https://dev.epicgames.com/documentation/unreal-engine/scalability-and-best-practices-for-niagara)
makes system count and significance budgeting first-class.
[Godot's particle API](https://docs.godotengine.org/en/stable/classes/class_gpuparticles3d.html)
makes simulation space and visibility bounds explicit. Borrow these
constraints, not a full graph editor, shader scripting language or per-spark ECS entity.

## Pass 3: Proposed contract and evidence gates

- Game content registers a preset: emission rate/burst, lifetime, velocity
  range, gravity, size/color over life, and blend/presentation category.
  Expose typed `burst(preset, pose, seed)`, `start_emitter(preset, source, seed)`,
  and `stop_emitter(handle)`; exact names are provisional. Start with
  world-space particles: a source may follow an entity, but emitted particles
  remain where emitted. Handles are world-scoped, generation-checked, and
  invalidated on teardown. On source despawn stop emitting; let old particles
  expire. Snapshots are read-only render input.
- The game creates the authoritative event; the world-scoped effects runtime
  queues and bounds it, and the renderer draws it. Use simulation time for
  spawn, pause and expiry, and interpolate or analytically sample simple
  motion for display. Same seed and tick sequence reproduces an effect
  within a backend, not necessarily bit-for-bit across GPUs. Count
  accepted, culled and budget-dropped particles. A budget drop never changes
  damage, collision, visibility to AI, or whether an attack was committed.
  Keep spell telegraphs and their attack timing independent of particles.
- Prototype a small burst at a resolved wand impact and subtle persistent
  spores outside the combat cue. Keep damage, projectile collision, wand
  light, and the spore warning shape separate. No particle physics queries,
  arbitrary shaders, lights per particle, or particle replication in v1.
- Compare off, CPU-expanded and CPU-instanced at 512 / 2,048 / 8,192 visible
  particles with both sparse sparks and overlapping mist, same camera path,
  resolution, AA and terrain quality. Use five warmed Windows runs per
  configuration and separate simulation/packing CPU, upload bytes, CPU
  submission, and GPU pass time from a GPU profiler; report p95/p99 frame
  deltas, drop counts and memory plateau after repeated room transitions.
  Verify hit/terrain/expiry start conditions, emitter stop/despawn,
  pause/resume, repeated seeds, and saturation with gameplay unchanged.
  Revisit compute only if intended workloads still miss frame budget and
  measured CPU update/packing or upload is the bottleneck. If fill or alpha
  ordering dominates, reduce screen coverage or change blending instead.
