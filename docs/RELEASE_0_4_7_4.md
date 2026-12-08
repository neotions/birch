# Birch 0.4.7.4 Alpha: item interfaces

## Try the flashlight

Pick up the flashlight with F or right-click in Hazardous Realm or the Laboratory, then equip slot 6. With no usable target under the crosshair, either input toggles the flashlight; left-click remains an explicit toggle. A real world interaction takes priority for F and right-click. Shovel right-click still places a carried voxel, even when the tool is worn out. The battery starts at 20 and drains at 0.1 per simulation second while equipped and on. At zero it switches off. Stow it and it turns off without losing the remaining battery.

## Engine and game boundary

- `ItemAttributeSchema` describes stable namespaced keys and types; `ItemInstanceAttributes` holds live state. Attributes support checked fixed-scale scalars, finite Vec3 values, bools, and bounded temporary overrides. Temporary values expire against the fixed clock and never restore stale base state. The game declares units and meanings.
- `WorldItemDefinition`, `register_world_item`, and `spawn_world_item` are the authoring entry points for native game code. Pickup preserves the generation-checked item handle. The world validates actual ownership and equipment, stages action writes, and records the accepted action after state publication. A depletion fact is distinct from a use. The built-in consumable is retired only after successful consumption, not at pickup.
- `LightEmitters` attaches a spotlight to any live entity handle. A held item can supply an attachment pose without moving or owning the camera; a placed object uses its world transform. The renderer currently consumes one spotlight selected by priority and stable handle order. It has no flashlight rules.
- [The demo flashlight](../games/birch_demo/flashlight_item.hpp) defines the charge, rate, toggle, tint, authored emitter and power rules through those entry points. The shovel retains its terrain receipt path but spends from the same typed scalar storage; no charge on rejected edits.
- This does not add saves, charging, generic inventory stacking, Lua bindings for every new native API, or multi-spotlight rendering.

See the [design research](BIRCH_ITEM_ATTRIBUTES_RESEARCH.md) for alternatives and acceptance cases.

