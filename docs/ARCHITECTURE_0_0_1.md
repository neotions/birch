# Birch 0.0.1 architecture and boundaries

> Historical initial slice. Use [current architecture](ARCHITECTURE.md) for Birch Demo.

Birch begins with a finite native movement game that can be built, inspected and
changed through files. The larger architectural direction is a small reusable
engine vocabulary with bounded native operations, validated content and gameplay
rules outside the engine. This document describes the implemented slice; future
ideas are labeled explicitly.

## Ownership and module boundaries

| Module | Owns | Does not own |
| --- | --- | --- |
| `birch_world` | Materials, sparse voxel truth, bounded edits, section geometry | SDL, Jolt, Lua, persistence or streaming |
| `birch_content` | Typed YAML loading, diagnostics and value-only Lua bridge | Rendering or physical body lifetime |
| `birch_physics` | Jolt world, section colliders, capsule motor, probes | Camera presentation or gameplay score |
| `birch_render` | SDL window/GPU lifetime, meshes, shaders, scene/UI draw | Authoritative collision or game rules |
| `app/main.cpp` | Fabric session, input, fixed ticks, camera/HUD integration | A general ECS or editor framework |
| `games/fabric` | Content, timer, ordered gates, pickups, score and respawn rules | Raw native world/physics pointers |

The six public conceptual families are identity/state, space/world,
motion/contact, actions/changes, time/scheduling and presentation. They are a
vocabulary for keeping boundaries coherent, not six inheritance hierarchies or a
large ECS. The initial C++ headers expose only useful narrow pieces of that
vocabulary. The Lua API is narrower still: six checked callbacks for this game's
run lifecycle. It does not yet bind arbitrary entities, world edits, projectiles,
abilities or a general scheduling service.

## World state is separate from work size

- Storage chunks address `32 × 32 × 32` cells by signed integer coordinates
- A uniform chunk stores one material ID with no dense cell array; a mixed chunk
  uses a contiguous `uint16_t` array (65,536 cell-storage bytes)
- Empty locations in Fabric's finite fully resident world are known air. The native
  sparse mode can explicitly report unloaded cells. Outside-world is a third state
- Rendering and collision use `16³` sections, with section-local geometry and a
  world-space origin. Neighbor occupancy participates in boundary face generation
- Material solidity and visibility are separate native properties. Collision
  surfaces are derived from solidity, independently of visual material faces

Negative coordinates use floor division and positive local remainders. Native
reads expose status; convenience occupancy helpers treat missing/outside cells as
air, so a caller needing a closed loading boundary must use the status-aware API.
Queries never implicitly load or generate neighbors. The finite authored map
loader is more restrictive than the underlying native coordinate domain.

### Edit contract

`World::edit` accepts a bounded batch of cell/material writes, with optional
expected-old-material guards. It validates the entire batch, prepares replacement
storage and affected section meshes, then commits the new world revision. Failure
returns a typed error without publishing partial voxel truth. Duplicate cell
writes have ordered last-write semantics. A no-op does not bump the revision.

Default budgets cover edit cell count, distinct chunks, rebuilt sections, resident
chunks, and both transaction/resident visual and collision vertices. See
`WorldLimits` in `engine/include/birch/world.hpp` for authoritative numeric defaults.
These are synchronous finite operations on one owner thread. They are not a job
queue, streaming system, infinite world or an asynchronous transaction ticket API.

A successful edit invalidates prior mesh references. Consumers must adopt the
matching revision. Jolt section replacement rejects stale revisions. Tests cover
voxel-to-physics replacement, material solidity and removed colliders. The
application currently builds a whole session on load/reload; it does not expose
interactive terrain editing through Lua or claim a cross-subsystem async commit.

## Identity, proximity and triggers

The native `EntityRegistry` uses slot-plus-generation handles, bounded capacity,
and spatial buckets separate from voxel chunks. A stale handle is rejected after
despawn/reuse. A nearby query has result, examined-entity and bucket limits and
reports invalid/incomplete results explicitly. It queries entity centers with
inclusive spherical boundaries, filters tags, and returns stable sorted handles.

`SphereTrigger` reports discrete enter/exit membership, including the next update
after spawn, teleport or despawn. Optional hysteresis suppresses boundary chatter.
An incomplete query does not invent exits. It is not swept pass-through detection.
These reusable native helpers are tested independently; Fabric's authored gate
and pickup checks currently operate directly on its small bounded content lists.

## Motion and presentation

Jolt owns physical contact. The player is a capsule motor with explicit dimensions,
grounded acceleration/braking, air acceleration, gravity and collision-safe
teleport. Jump speed derives from configured gravity and jump height. Coyote time
and input buffering are movement rules with finite windows; they do not permit
unlimited midair jumps. Steps, slope limits, wall/ceiling response and section seams
have dedicated regression cases.

Y is up, authoring distance is meters, and player/spawn/checkpoint poses describe
feet position. Fabric schema 1 fixes a one-meter voxel and a 120 Hz simulation tick.
Rendering has its own cadence. Long frame gaps do not trigger unlimited simulation
catch-up; the run becomes practice when continuity is lost.

First-person and follow modes share the same body and velocity. Follow camera uses
native sphere sweeps for obstruction. Orbit is inspection, leaves the player's
physical body in place, stops gameplay ticking and invalidates the timed run.
Switching view is not permission to turn the physical player into a flying camera.

## Content and Lua trust

YAML is parsed and validated into typed structures before a session is published.
Schema version 1 and game API version 1 are independent of engine version 0.0.1.
Unknown/duplicate keys, unsupported tags/aliases, non-finite values, escaping paths,
broken references and blocked spawn definitions produce diagnostics. No save
format version exists because persistence is not implemented.

Lua owns the timer, gate order, restart/respawn rules, score and run snapshot. The
bridge passes copied values, validates outputs, and exposes no raw engine pointers.
An allocation budget and instruction hook reduce accidental runaway scripts. The
restricted libraries are **not a hostile-mod security boundary**. Trusted local
packages are the only current supported trust model.

F5 creates and validates a complete replacement. Success resets the session;
rejected content retains the current session with an error. No arbitrary closure
migration or native-code hot reload is promised. Exact callback definitions are
in [the Fabric contract](../games/fabric/README.md).

## Renderer and assets

Rendering uses SDL3 GPU Vulkan (Windows/Linux) or Metal (macOS), shipped SPIR-V/MSL shaders, depth-tested voxel
triangles and a small original raster-font HUD. Geometry, colors and decorative
scene elements are original project content. There is no external model, texture,
font or sound-asset dependency. Some course presentation remains in the host
executable; not every visual element is currently data-driven.

Vulkan and Metal shader paths are supplied; only Linux Vulkan has been executed
in the current validation record. SDL's wider API does not
make the game automatically supported on Metal or Direct3D. There is no current
asset importer/cache pipeline, skeletal animation or audio system.

## Next architectural increments, not current features

1. Measure movement feel and performance on named target hardware; conduct real
   human course playtests and fix concrete regressions
2. Add an explicit game-facing bounded world-edit capability, with matching visible
   and collidable revision adoption
3. Earn asynchronous work, streaming and persistence with stale-result, memory,
   queue and interrupted-write tests
4. Prove reuse with a small second game and scheduled living-world example
5. Add projectile/NPC helpers only when their movement/query/ownership contracts
   are clear and covered by tests

Networking, save migration, ecology, broad mod isolation, a graphical editor,
controller/remapping support and cross-platform distribution remain future work.
Seeded/repeatable scenarios do not imply deterministic simulation across hardware.
