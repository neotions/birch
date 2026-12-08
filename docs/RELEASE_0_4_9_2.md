# Birch 0.4.9.2 Alpha: Behavior API

The Night Shade stays behind solid glass and cannot attack or deal damage. Walk sideways past the window: it turns to follow you. Leave the viewing area and it turns back. The swarm stays decorative.

Behavior policies read a value snapshot after the fixed tick commits. They return an intent, not a world mutation. The runtime validates and publishes facing; presentation interpolates toward that value independently of render rate. Registration is sparse, decision intervals are staggered and entity handles are checked by generation. This first slice implements Face only. Move and Interact are deliberately deferred until they can go through the shared motor and gameplay command paths respectively.

The Lab authors the gaze ranges, idle direction and decision interval in Lua. The engine evaluates the state machine entirely in C++; Lua runs only when loading the definition. Damage, pathfinding, camera control, and behavior trees are not part of this slice.
