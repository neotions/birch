# Birch 0.4.9.3 Alpha: Per-entity aggro

Aggro is an opt-in behavior component on a live entity, not an automatic consequence of a faction or aggression tag. The game supplies an eligible candidate and can further constrain eligibility through a read-only gate. The runtime doesn't search the world or infer hostility.

A profile sets acquisition range, release range, home leash radius, and how long an entity waits after dropping a target before it can reacquire. Distances are three-dimensional and in metres. Keep release range at least as large as acquire range to stop targets from flickering on the boundary. Neither the actor nor the target can be beyond the leash from the actor's home. Losing eligibility drops the target on the next decision; stale generations and dead targets are never returned to callers. Aggro is a target, not permission to move or deal damage.

The Lab configures the Night Shade at 6.25 m acquire, 7.25 m release, 8.0 m home leash, and 0.5 s reacquire delay. Its eligible target is a live player at the viewing window. The display turns smoothly to look at the player but remains behind glass without attacks or damage. The independently animated swarm has no aggro profile. Other worlds are unchanged.
