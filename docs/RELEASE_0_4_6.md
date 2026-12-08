# Birch 0.4.6 Alpha: Hit Lane

In The Laboratory, open the map with M and look for **Hit Lane** in the Environment room, beside the movable partition. Stand on its east side. Look at the blue **Instant pulse** console or the amber **Traveling marker** console and press F (controller X). Use the partition control to compare hits and blocked paths. F3 shows the last completed action, result, simulation tick, and contact fraction. A scored plate lights up; the traveling marker's drawn size is visual only.

Both modes use a shared, headless point query against committed voxel material and explicit hitboxes. Instant contact tests the start pose. Traveling contact sweeps the full fixed-step displacement against moving target bounds. Unknown terrain stops a query; it isn't air. The Lab owns its target lights and local two-console controls. This is not an inventory emitter, a finite-radius collider, or a damage system. Other worlds have no Hit Lane.

For a deterministic gameplay capture on a graphics-capable host: launch the existing World Playtest executable with `--record-hit-lane PATH`. Use a new path; the game writes gameplay frames at 24 frames per simulated second. This capture uses the same interaction and fixed simulation route; it is not a manual-input test or a frame-pacing benchmark.
