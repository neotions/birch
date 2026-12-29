# Fabric: The Tideline

> **Deprecated demo.** Select [legacy](../../docs/BUILD_SCOPES.md) explicitly for the original course and its CLI tests.

An original, finite movement course for Birch 0.0.1. Turquoise reefs, warm coral,
golden paths, seafoam crowns and deep navy rock are authored directly in YAML.
There are six ordered gates and seven collectible pearls. The main route is
connected, with wide bridges and two deliberate one-meter jumps. Two optional
stepping stones offer a short side challenge. No external art assets are needed.

## Play

Move along the cream/golden trail toward the next gate. The clock starts with
movement. Collecting pearls adds score, and the final ordered gate freezes the
clock. Falling returns you to the last reached gate while the clock continues.
Restart clears the whole run, including collected pearls. Orbit inspection or
a paused timed run can be marked as training by the host, visible in the HUD.

See the repository README for the exact controls and build/run commands.

## Package files

- `game.yaml`: package identity, schema/API versions, camera and resource paths
- `definitions/player_motor.yaml`: capsule, speed, acceleration, gravity and jump
- `maps/reef_run.yaml`: palette, terrain, spawn, gates and pickup prefabs/instances
- `scripts/game.lua`: run rules and HUD strings

Authoring distances are meters and time is seconds. Schema 1 fixes one-meter
voxels and 120 Hz simulation. Y is up; yaw zero faces positive Z. Spawn and gate
positions describe the player's **feet**. Terrain `min` and `max` are inclusive
integer cells, so a box ending at Y=0 has its top surface at Y=1. Later terrain
boxes repaint overlapping cells without creating extra physics surfaces.

All fields shown in the example files are required. Sequences express ordering;
mappings do not. Material IDs and names, checkpoint IDs, prefab IDs and pickup
instance IDs are unique in their respective lists. Material zero is reserved for
air. Material names are limited to 128 bytes, and `birch:air` is reserved.
Palette IDs must appear in contiguous ascending order starting at 1. Colors are RGB components in [0, 1]. Prefab `shape` currently accepts only
`sphere`; instances inherit radius, color and score from their prefab.

## Validation and limits

The loader publishes a complete typed configuration only after all files pass.
Errors provide stable code, file, one-based line, schema path and readable text;
`Diagnostic::json()` provides the same fields for tools. Unknown fields, duplicate
keys, aliases/anchors, explicit YAML tags, multiple documents, merge keys,
non-finite numbers, unsupported versions, broken references and blocked spawn
capsules are rejected. The scalar subset uses base-10 integers and finite decimal
numbers, not YAML's implicit booleans or timestamps as numeric values.

Package paths must be relative, contain no parent traversal, and resolve to files
inside the canonical package directory. Symlinks cannot escape that boundary.

Current bounded-slice limits:

- YAML: 2 MiB/file, 32 nesting levels, 50,000 nodes
- Script source: 128 KiB, text Lua only
- Map cell coordinates: -4096 through 4096 on each axis
- Terrain: 512 boxes and 250,000 authored cells, counting overlaps
- Materials: 32, with contiguous ordered numeric IDs starting at 1
- Ordered checkpoints: 1 through 32
- Pickup prefabs: at most 16; instances: at most 128

Motor air acceleration and maximum slope must be strictly positive, and the step
height must be between 0 and 0.5m. Authored motor limits are a conservative subset
of the native controller domain.

These are local-course contracts, not an infinite-world feature promise.

## Lua API 1

The entry script returns a table with these six functions. The engine calls them
only on the simulation/main thread. Inputs and outputs are values; Lua receives
no world arrays, body pointers, renderer handles or filesystem API.

| Callback | Input | Result / purpose |
| --- | --- | --- |
| `on_start(config)` | Title, spawn, checkpoints, pickups | Initialize all rules |
| `on_tick(dt, moving, checkpoint_hit, pickup_hit)` | Seconds, boolean, one-based indices | Update the run |
| `on_restart()` | None | Reset all run state |
| `on_respawn()` | None | Return `{x, y, z}` feet position |
| `on_invalidate(reason)` | Short reason string | Mark the current run as training |
| `snapshot()` | None | Return a checked run-state table |

Trigger index zero means no contact. Nonzero indices refer to the YAML sequence.
Only one checkpoint and one pickup event is delivered per tick; the host can
present an overlapping uncollected pickup on a later tick. The host checks indices
before calling Lua. This game's rules ignore out-of-order gates and repeat pickup
contacts. Triggering the final gate before previous gates cannot finish the run.

`config` contains:

- `title`: package title
- `spawn`: `{x, y, z}`
- `checkpoints`: sequence of `{id, x, y, z}`
- `pickups`: sequence of `{id, score}`

A snapshot must contain booleans `started`, `finished`, `valid`; finite numeric
`elapsed`; nonnegative integer `checkpoint`, `score`, `respawns`; a boolean
`collected` sequence with one entry per pickup; and strings `hud_title`,
`hud_status`, `invalid_reason` of at most 256 bytes each. `checkpoint` is the count
of gates reached, so zero means the initial spawn. The bridge validates the entire
snapshot before replacing the previous C++ value. Invalid results or protected Lua
errors raise `ScriptError`; the host must stop the failed rules session rather
than continue with partially updated gameplay.

The timer, gate order, respawn choice, restart behavior, score and HUD are owned by
Lua. Modify these rules without rebuilding the native engine. Native code owns
fixed ticking, trigger detection, movement, collision and drawing.

## Resource and trust model

Each rules state has a 4 MiB tracked Lua allocator and each callback/module entry
has a 100,000-instruction budget. Protected calls report errors with script source
locations. The host exposes base/table/string/math/UTF-8 facilities, omitting
OS, I/O, package loading, debug and coroutine libraries. Dynamic code loading,
metatable modification, printing, manual garbage collection, random state and
Lua-side `pcall`/`xpcall` are omitted. Removing protected-call functions prevents
accidental loops from swallowing the host instruction-budget error.

**Game packages are trusted local code.** The restricted bridge reduces mistakes
and bounds ordinary Lua allocations; it is not a security sandbox for hostile
mods. Instruction hooks do not bound arbitrary native-library work, and Lua's
allocation cap excludes host/runtime memory. Public untrusted packages require a
separate isolation design. Edit/reload currently resets the rules session; there
is no arbitrary closure migration or persistent best-time save yet.
