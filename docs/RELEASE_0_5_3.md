# Birch 0.5.3 Alpha

## Dangerous Realm
- Night, Lantern, and Prism Shades have visible close-range damage rings and independent casts. The eyes brighten before a bolt leaves; casts and bolts use the existing lighting APIs. Cover can interrupt the cast, and the released bolt does not track the player.
- Cave Giants close the gap, brace for a committed frontal swing, and retrace their path when they lose the player. The Giant is a local room guardian, not a general-purpose pathfinder.
- The sword applies damage at the point in its swing where the blade crosses the reticle, using the aim at impact. The wand’s handling, cast timing, and sound are unchanged. Its bolt now reaches 30 meters and has its own emissive core and soft halo, independent of its light on nearby terrain.
- The visual hit marker is unchanged. Its audio cue is now a soft, low-passed tap.

## Engine boundary
The shared engine gains a checked, short grounded actor step. It validates destination clearance, support, and ready terrain before committing a pose. Pursuit, retreat, casting, attack timing, and damage are authored in the demo. The Dangerous Realm packed world is unchanged.