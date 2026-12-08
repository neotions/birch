# Birch 0.4.8.0 Alpha: Objectives

## Play it

- **The Laboratory:** Look for **Raise the Lab partition** in the Environment room. The marked control uses the real moving solid. An occupied doorway can block lowering it; pressing a blocked control does not change the objective. Raising completes the objective; successfully lowering reopens it.
- **Hazardous Realm:** Follow the northbound trail to the **Survey Berry** and pick it up normally (**F** or contextual right-click). The marker moves to the south trailhead. Cross the rainforest carrying that exact berry; enter the marked delivery area to turn it in. After a short completion notice, the berry and objective reset. The player stays where they are. The Survey Berry is not the existing curative Moonberry.
- The north-up minimap and **M** map read the same objective markers. An off-screen marker indicates the direction to the active objective. The two views share the navigation tile cache, not a second copy of terrain or objective state.

## Engine and game boundary

`ObjectiveStore` owns a bounded set of world-local, generation-checked objectives. `WorldPlay` exposes create/read, set state, set marker and remove. Active, inactive, completed and failed are mutable states; completion and removal are different changes. Stale handles, equal writes and invalid writes produce no fact. Games choose which transitions they want and what markers to expose; the engine does not define quest chains or rewards.

On the simulation owner thread, a successful mutation commits before queuing `ObjectiveChanged`. A dispatch batch is frozen: observers can enqueue commands, and facts emitted by those commands are delivered in a later batch, not recursively. The Lab reads a real `SolidMoved` fact; the berry checks committed ownership and position. F3 reports objective changes and item pickups. Map widgets only read committed state.

This release's state is session-local. It does not add quest persistence, networking, an explosion room, or a browser port.

