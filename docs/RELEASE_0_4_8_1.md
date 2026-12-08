# Birch 0.4.8.1 Alpha: Laboratory Explosion Chamber

In The Laboratory, follow the central hall past Lighting Chamber to the west
door opposite the Overlap wing. The full map marks **Explosion Chamber**.
Aim at the amber **Voxel burst** control and press **F** (controller **X**) to
remove a walkable opening from the test wall. The blue control restores the
wall. Step out of the opening before resetting; Birch rejects an occupied
reset instead of moving or trapping the player.

The wall edits 74 cells in one transaction across two streaming columns.
Collision and visible geometry switch together. The authored wall frame and
floor do not change. The removed blocks simply disappear: no pickups, falling
blocks, or debris bodies.

The demo owns the chamber geometry, controls, stencil and behavior. The
engine provides inspectable interaction props and occupancy-guarded terrain
transactions. Chain reactions, movable props, and frame-pacing benchmarks
are future work, not features or measured performance claims of this slice.

Animation is deliberately out of scope here. The animation library is planned for 0.4.9.
