# Birch 0.4.7.4 research: typed item attributes and secondary actions

**Status:** proposal for review, December 7, 2026. Source inspected in the Windows 0.4.7.3 checkout. No gameplay code, bindings, or release version changed for this research.

## Decision

Evolve the item-attribute code Birch already has. Give each item definition a validated, immutable attribute schema, and each live item instance its own state. Use **scalar, Vec3, and bool** as distinct value types and support **temporary typed overrides** that reveal the *current* underlying value at expiry. Keep IDs, validation, fixed-tick writes, expiration, and action dispatch in C++; game content defines the attributes and what using the item means. The engine should never need to know the word “battery.”

Use the flashlight to prove the new path and keep the shovel as the regression gate. Treat **F and right-click as aliases for the same contextual secondary action**, without removing the current working left-click toggle or shovel placement.

## What Birch already does, and what breaks if we extend it carelessly

| Source | Observed behavior | Implication |
| --- | --- | --- |
| [ItemAttributes](../engine/include/birch/item_attributes.hpp) and [tests](../tests/item_attribute_tests.cpp) | Eight-slot, trivially copyable inline block of signed 32-bit min/max/current values. Rejects duplicate IDs, invalid data, out-of-range writes, and oversized unsigned spend before narrowing. | Extend its contract; don't replace it with a string-keyed bag or allocate an item component on every entity. Maintain the shovel's exact whole-number semantics. |
| [Terrain tool](../engine/src/terrain_tool.cpp) | Copies attribute state to prepare a spend and publishes after successful world-edit commit. An in-flight edit can fail or be retried. | A migration must not reintroduce double-charge, failed-edit charge, or copying an old whole state over a newer write. Revalidate the transaction owner and current resource; publish only its staged debit after the terrain commit, on the same owner tick. |
| [Flashlight](../engine/src/laboratory_lighting.cpp) | One special runtime record with an entity handle, carry flag, and on/off bool. Its beam color and size are constants. There is no battery. | Preserve the existing handle across pickup. Move mutable item values to common storage; remove the duplicate flashlight bool rather than sync copies. Keep the existing render spotlight as a consumer of state. |
| [Input routing](../app/world_main.cpp), [pointer rules](../app/player_panels.hpp), [controller mapping](../app/world_gamepad.hpp) | **F (controller X) performs world interaction**, including picking up the flashlight. Captured **left-click toggles the equipped flashlight** in slot 6. **Right-click places with the shovel**; the old flashlight test explicitly rejects right-click. Bag clicks already have their own semantics. | This is a new action route, not restoring a broken F toggle. Do not implement it as a synthetic F keypress or globally replace right-click. |
| [Tick and facts](../engine/src/world_play.cpp), [entity registry](../engine/include/birch/entities.hpp) | Item use and interaction currently arrive as different inputs. ItemUsed names actor, item and definition, but not the action. Character effects already have a due-deadline index. | Resolve competing intents once on the owner tick. Reuse the scheduling principle and event-command boundary, not the character-only effect payload. |

## Data and lifetime contract

- **Definitions** declare a namespaced content key, type, default, and applicable bounds; scalars also declare unit and supported precision. Build compact runtime IDs at load, validate conflicts, and do not use load-order IDs as a durable format. Keep static metadata shared per item definition. Make schema mistakes fail at load with the item and field name.
- **Instances** have a sparse optional state block keyed by the full generation-checked item handle, scoped to the world/session. An unowned item is not an invalid item. Pickup and equip change ownership or selection, not identity. Destroy invalidates state, pending commands, and scheduled work; stale handles cannot mutate a recycled slot. No spatial scan or per-frame polling of inactive items.
- **Scalar:** a checked integer payload with a schema precision, keeping durability at scale 0 and battery at scale 3. Reject out-of-range/nonrepresentable definitions and ordinary wrong-type writes, not silent coercion. Use explicit saturating debit for depletion, distinct from ordinary set. Use wide checked intermediate arithmetic. This is for gameplay scalars; it is not a proposal to replace Birch's floating-point physics or geometry.
- **Vec3:** one finite vector value, no implicit scalar splat, normalization, units, or vector promotion. Optional component bounds can be declared; a beam tint is linear RGB, not an engine-wide meaning of vectors. Reject NaN, infinity, and wrong arity at the authoring/API boundary.
- **Bool:** exactly true or false. No numeric conversion. Missing or unsupported is distinct from false or zero.
- **Temporary values:** use typed, expiring overrides first. Define them as active on [start tick, end tick), with expiry processed before that tick's use/drain. Reject zero duration and overflow; remove by effect ID. For overlapping overrides, pick higher priority, then newest engine-issued application sequence. Removing the top override reveals the next active one; expiry never writes back a saved old baseline. For this release, reject overrides on a spendable balance itself; temporarily change its drain rate or beam tint instead. No universal modifier algebra or effect DSL.
- **Readers:** expose base and effective values explicitly. HUD and F3 read snapshots; they do not write, recompute authority, or emit resource events. Resolve IDs at load; keep a small inline instance block or a sparse packed component, then measure before proposing a more complex storage design. Keep idle items off the update list; visit only active drain jobs and due expiries.

## Flashlight proof

| Field | Type | Default and ownership |
| --- | --- | --- |
| Battery capacity | scalar, units | 20.000; definition-owned maximum in 0.4.7.4 |
| Battery charge | scalar, units | 20.000 on creation; instance value bounded by 0 and capacity |
| Drain rate | scalar, units per sim second | 0.100; definition default with an optional timed instance override |
| Enabled | bool | False per instance; maintained by the game rule, not duplicated in rendering |
| Beam tint | Vec3 | Existing linear RGB (1.50, 1.43, 1.25); use a temporary tint in the Lab to prove vector reads actually reach the spotlight |

At 120 Hz, add the effective rate in milli-units per second to an integer remainder each powered tick, debit quotient by 120, and retain its remainder. For rates of 0.100 and 0.200 the numerators are 100 and 200. Rate changes do not discard fractions. At a real zero crossing, clamp exactly at zero, switch off the same tick, and report depletion once. Do not report an item-use success for an attempted turn-on at zero. Pause stops simulation time. Proposed stow/drop behavior: turn off immediately, keep charge and fractional remainder, and re-equip off. Don't add charging, multiple battery slots, saves, or multiplayer schema in this slice.

**Math check, not a runtime benchmark:** 2,160 powered ticks (18 seconds) leave exactly 18.200; 24,000 powered ticks (200 seconds) reach zero. A 5-second temporary 0.200 rate after 10 seconds at normal rate leaves 18.000, and expiry does not refund it. In a simple JS model, 128 seeded on/off schedules with a rate change, totaling 460,800 ticks, matched the closed-form accumulated integer numerator. Straight Float32 subtraction gave about 18.199615 at 18 seconds in the same calculation. That's not a visible defect by itself; reproducible threshold and accounting semantics are the reason to use exact resource units.

## Input and events

| Context | F / controller X | Right-click |
| --- | --- | --- |
| Actionable world target such as a pickup or lever, with the flashlight equipped | Interact with the target | Same contextual interaction |
| No actionable target, flashlight equipped | Toggle selected flashlight | Same toggle |
| Shovel equipped | Existing world interact | Existing voxel placement takes precedence; never falls through to interact on a failed placement |
| Bag, map, pointer mode, paused or unfocused | Existing panel behavior or no world action | Existing panel behavior or no world action |

Recommend **target first** so picking up items or using a Lab switch doesn't become harder with a flashlight in hand. Empty space, scenery, and hover-only entities are not actionable. Existing left-click remains an explicit selected-item use and may toggle even while aiming at an interactable. Start without a context menu. This is a default binding policy in the game/app, not a universal rule that F and right-click must always be identical.

On each tick, one resolver turns the contextual input into either a target interaction or a typed item-action request. Same-tick duplicate aliases collapse to one accepted intent; don't globally drop two distinct actions or apply two toggles to one press pair. Ignore key repeats and cancel stale requests when control context is lost. Revalidate actor, equipped item, and generation before mutation. Record one successful ItemUsed fact carrying the resolved action only after the mutation; input, rejected commands and post-commit facts remain distinct. Battery updates should not enqueue 120 Lua callbacks a second. A game can subscribe to a depletion threshold; engine scheduling and dispatch remain generic. If the clock or command order matters on a tick, expire overrides, resolve commands, debit for the resulting powered interval, then deliver facts from committed state. Keep the last meaningful F3 event readable.

## Alternatives and evidence

- [Fabric's item data components](https://docs.fabricmc.net/develop/items/custom-data-components) demonstrate typed namespaced instance data with definition defaults. Adopt that separation; skip Minecraft-specific stack equivalence and persistence until Birch has those contracts.
- [Epic's Gameplay Effects](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-effects-for-the-gameplay-ability-system-in-unreal-engine) separate authored effect data from runtime instances and distinguish durations from execution. Adopt the lifetime separation; don't clone an actor ability system or make floats pretend to be bools and vectors.
- [Luanti's shipped item dispatch source](https://github.com/luanti-org/luanti/blob/master/builtin/game/item.lua) separates secondary item use from pointed-world behavior. Apply that lesson as an explicit resolver and precedence table, not a simulated keyboard event.
- A map from strings to loosely typed values would ship quickly, but pushes missing/type errors into live play and makes transaction semantics vague. Per-item hardcoding is quick too, but leaves the next item with a second state path. A storage-wide ECS rewrite solves neither release problem. Favor one narrow typed contract with an independent test item instance and the real shovel migration.

## Implementation gates

1. Baseline: the existing five Windows ItemAttributes tests passed. The existing pointer test source was inspected; its standalone executable was not present at the expected path, so this is **not** a live input test.
2. Schema and lifetime tests: duplicate/conflicting IDs, bounds, scalar scale and overflow, invalid vector, wrong type, bool false vs missing, two instances, destroy/reuse, wrong owner, stow/re-equip, and no unrelated allocation for inert entities.
3. Simulation tests: exact battery values at 18/200 seconds, no debit when paused/stowed, expiry/tie/refresh policies as defined (new application sequence; no hidden automatic stacking), base writes during override, fractional remainder through rate changes, final debit at zero, and one depletion event. Existing shovel tests must still prove rejected/stale terrain work doesn't spend resources and zero-durability placement stays free.
4. Real input test in Windows: pick up the flashlight with F; equip 6; toggle using F, right-click and existing left-click; press both aliases together and see one toggle; look at a Lab switch and verify target precedence; stow, re-equip, and inspect charge in HUD/F3. Recheck shovel right-click and bag behavior. Replay at different rendering rates without changing sim-tick results. Use the existing release build path and leave other worlds unchanged.
5. Performance sanity: a pile of idle items should not enlarge the fixed-tick active work list. Compare allocations and attribute/update timings against the same routed world with several powered items and expiring overrides. Report actual measurements separately; the JS arithmetic model does not measure native runtime speed.

**Out of scope:** a context-menu framework, inventory stacking rules, battery charging, world saves, networking, per-frame Lua execution, and changes to other worlds' lighting.

