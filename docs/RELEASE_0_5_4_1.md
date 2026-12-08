# Birch 0.5.4.1 Alpha: Mountain Vista prop plane

One unarmed prop plane sits on Mountain Vista's existing grass-and-gravel runway. F boards while looking at the plane and dismounts only when stopped on clear ground. W/S adjusts the persistent throttle; A/D steers on the ground and rolls in flight; up/down raise/lower the nose; Space brakes on the ground. With A/D released the wings settle toward level. The mouse looks around and holding right-click orbits the chase camera, without steering the plane.

## Engine and game

- Birch provides a reusable fixed-tick flight movement path, mounted pose commits, swept collision queries, and camera clearance. The existing zip line still uses the simpler translation-only mount call. The player's identity, health and inventory survive the handoff.
- Mountain Vista supplies the plane's coefficients, control mapping, collision probes, boarding, model and cockpit/propeller presentation. The flight movement path is not a second physics system, a scripted camera ride, or a raw Jolt API exposed to game content.
- Jolt handles proxy sweeps and terrain contacts. Flight uses speed-dependent lift with drag and stall behavior; it does not simulate a real aircraft. Wing, fuselage and tail probes check an ordered segment of accepted motion. Collision-ready columns are checked before it commits. See [Jolt architecture](https://github.com/jrouwe/JoltPhysics/blob/master/Docs/Architecture.md) and [NASA lift equation](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/lift-equation/).
- This does not add aircraft guns, fuel, crafting, attachment to a second player, multiplayer, or a terrain rebake.
