# Birch 0.4.9.1 Alpha: Night Shade observation

The active Lab room name now sits directly under the minimap, clear of the hotbar.

The Laboratory has a Night Shade observation window on the west side of the central hall, between Lighting and Explosion. It is marked on the map. The glass is ordinary solid voxel glass. The translucent Night Shade has pale violet eyes. It and its swarm are two passive entities; neither can attack, damage, or react.

The exhibit exercises two independent repeating animation phases (hover/breath and swarm orbit) through Birch's presentation API. Both are paused by the world pause menu. The renderer does not set entity attributes, generate events, or change positions in the simulation. The game owns the artwork, orbit parameters, and the room; the engine owns the timing and the existing geometry/collision support.
