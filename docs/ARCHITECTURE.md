# Birch engine contracts

This is orientation for the Windows 0.5.6-alpha checkout, not a frozen SDK
or proof that the demo host is already a fully general embedding surface.
The [initial Fabric architecture](ARCHITECTURE_0_0_1.md) is a historical record.

| Boundary | Engine | Demo or host |
| --- | --- | --- |
| World identity and source | [World](../engine/include/birch/world.hpp) supplies sparse cells and guarded edits. [WorldDefinition](../engine/include/birch/world_scene.hpp) is the authored provider contract, not live session state. [WorldPlay](../engine/include/birch/world_play.hpp) owns the running simulation. | [Demo recipes](../games/birch_demo/world_catalog.hpp), pack selection, spawn, authored terrain, materials, flora, fauna and game rules. |
| Terrain and views | [Column policy](../engine/include/birch/chunk_streamer.hpp) decides demand and tickets. [Column runtime](../engine/include/birch/column_runtime.hpp) schedules CPU builds and owns publication and collision readiness. [TerrainViews](../engine/include/birch/terrain_views.hpp) separates exact occupancy, navigation/cartography and exterior views. | Select the provider and presentation settings. Navigation may show a basin floor where exterior sees a roof; neither view replaces collision or exact voxel reads. |
| Entity and gameplay | [Entity registry and facts](../engine/include/birch/entities.hpp), [item definitions](../engine/include/birch/world_items.hpp), [behavior](../engine/include/birch/behavior.hpp), [objectives](../engine/include/birch/objectives.hpp), mount/movement and effect execution. | Names, abilities, triggers, outcomes, loot and authored attack patterns. Use validated requests; UI actions and visuals are not authoritative state. |
| Presentation | [Renderer](../engine/include/birch/render.hpp), [shared UI components](../engine/include/birch/ui_components.hpp), [animation](../engine/include/birch/animation.hpp), [audio](../engine/include/birch/audio.hpp). | Camera, input mapping, appearance, authored sounds, UI style and data views. The playable demo uses SDL3 GPU and Jolt in the native stack, not a second game-specific engine. |

## A frame and its terrain work

The host gathers input. CPU workers sample or decode columns, generate meshes
and stage the results independently of the fixed simulation. The owner thread
collects only current results, budgets GPU uploads and collider publication,
then the 120 Hz world uses ready terrain for movement and applies game facts.
The host builds presentation geometry and submits commands through SDL3 GPU.
Graphical settings do not redefine authoritative terrain. The trace measures
host wall phases, CPU time and renderer API waits; it is not direct GPU
execution or display timing. See the [repeatable benchmark](RELEASE_0_5_5_0.md#vista-benchmark-protocol).

The [pack reader](../engine/include/birch/packed_world.hpp) mounts immutable
`BIRCHWP1` base data over the game definition. A recipe revision is distinct
from pack format version and game release version. Complete packs require their
declared occupancy; Mini keeps an inherited footprint and XTREME intentionally
uses deterministic authored data outside its baked area. Unavailable data is
not an instruction to treat the world as air. Session edits and entity state
are not durable multiplayer or save data.

## Design rules worth defending

- Give game objects identity and capabilities; do not make plants purely
  renderer decorations. Streaming allocation, simulation frequency and mesh
  batching are not entity identity.
- Parallelize bounded, immutable work on CPU first. Keep storage, scheduling,
  gameplay and presentation separate, and measure before changing budgets.
- Let games declare rules and tuning; keep hot loops and state ownership in
  native code. Fabric's Lua callbacks are its existing contract, not a claim
  that Birch Demo's complete engine API is bound to Lua.
- Believe evidence, not the name of a subsystem. The native host still
  composes game-side systems, packs still use authored definitions, and
  synchronous minimap refresh is a measured hazard. Verify these boundaries
  rather than claiming perfect separation.

The [review brief](RELEASE_0_5_6_1.md#independent-review) gives concrete paths and counterexamples.
