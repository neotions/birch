# Birch movement research: the sprint slide
December 6, 2026 · Candidate for 0.4.7 · Research, not a feature build

## Recommendation

Implement **one opt-in slide state on the existing character motor**. Use a shorter real collision shape, preserve incoming velocity, limit steering, and keep the low stance until standing actually fits. In the first Lab profile, let sprint → slide → jump feel good on flat ground and a smooth ramp. Do not add an entry impulse, infinite slide-hop chains, a new terrain generator, or a runtime scripting callback for every tick. Peaceful Realm's existing walk, sprint, step and swim paths stay unchanged.

Battlefield 2042 and Titanfall are references for the feel, not specifications to clone. [EA’s BF2042 8.2.0 notes](https://www.ea.com/en-gb/inside-ea/news/battlefield-2042-update-notes-8-2-0) identify sliding as crouch during sprint and show it disabled for a particular mode. That’s the right capability/policy split for Birch. No attempt here to infer either game's unpublished acceleration constants.

## Where it fits in Birch

I inspected the active Windows checkout without changing source or running the game. The existing app already turns SDL input into world-space intent and consumes a jump edge once at the **120 Hz** fixed step. WorldPlay resolves wetness and movement modifiers before calling CharacterMotor. Under this motor, Jolt 5.3.0 resolves contact, stair assist and floor snap. Current World defaults are a 0.35 m radius, 1.80 m standing rounded cylinder, 5.60 m/s unbuffed walk, 10.15 m/s sprint, 24 m/s² game gravity, and 0.42 m walk step-up for one-third-metre voxels. These are source-derived configuration values, not a measurement of achieved travel.

The motor has two traps for a naïve slide:

1. `engine/src/physics.cpp:449–461` accelerates toward a desired horizontal speed every tick. On release it normally brakes hard; that's appropriate for walking but erases the point of a slide. Later the flat-foot path deliberately restores horizontal intent (lines 524–529) for stair traversal. **A slide branch must bypass both behaviors**. Retain collision-clipped tangential momentum; do not restore the pre-wall speed on the next tick. Consume actual contacts, not the presented camera delta; if reconciling velocity against progress, exclude platform carry, vertical floor snap and overlap depenetration.
2. The current shape and several queries assume standing height. `CharacterMotor::Impl` constructs a foot-anchored standing shape (lines 339–355); its clearance helper still uses standing-height midpoint (lines 363–378); `WorldPlay::eye()` starts from 1.65 m (`world_play.hpp:107`). Merely lowering the camera leaves the actor standing physically. Making the collider shorter but not updating use-ray origins can let the actor point through a roof. A visual tween may remain, but authoritative eye, interaction, collision and occupancy must follow the accepted stance. Keep render smoothing bounded so the presentation camera cannot pass through the ceiling.

Keep `MotorConfig` and fixed-step call sites. Add small generic types, appended to existing aggregates so callers retain defaults:

```cpp
struct SlideProfile {
    float total_low_height_m = 1.05f;  // Same radius, feet remain fixed.
    float min_entry_sprint_fraction = 0.80f;
    float stop_speed_mps = 4.0f;
    float drag_mps2 = 7.0f;
    float max_duration_s = 0.85f;
    float steer_deg_per_s = 60.0f;
    float speed_cap_mps = 14.0f;
    float slope_gravity_scale = 0.0f;  // First Lab control: evaluate separately.
};
// opt-in per actor/controller profile: optional<SlideProfile>, absent by default
// input: crouch_pressed edge, crouch_held state; existing jump/sprint/analog direction
// output snapshot: locomotion, stance, feet, body_height, eye_origin, grounded,
//                  support_id/normal, actual velocity; typed transition facts optional
```

Field sketch, not a public ABI. Validate finite values, positive thresholds and clearance, low height strictly between the required diameter and standing height, enter > exit, sane max speed/turn/tick duration. Use the game action map for crouch; `C` and the east gamepad button already mean dive in World, so don’t hijack them. The movement API receives intent, never a keyboard constant. Test controller analog steering with the same path. Lua/config may author numeric profiles; the engine owns fixed-tick behavior and body changes. No Lua execution in this loop and no new entity manager. Feed the controller's pose to whatever hitbox system 0.4.6 introduces; hurtboxes, attacks and damage remain game/interaction data. A short movement collider is not automatically a rule for which attacks can hit.

## State and order of operations

Store **stance** (standing/low) separately from **locomotion** (normal/slide/air/water). A slide can end with the actor still low. Shape is the authority for stance; a rejected change cannot flip it.

1. At the established fixed-tick boundary, read the current committed World collision and already-resolved locomotion modifiers. Suppress gameplay edges in menus, pointer-capture UI, focus loss and reset; buffer at most one intentional edge until the next simulation tick. Consume it once even if the render frame advances multiple ticks. A no-profile actor takes the old path untouched.
2. Start only on a new crouch edge, valid walkable support, dry, above minimum **actual** support-relative speed, with sprint intent or a short explicit armed grace window if playtesting calls for it. Do not accumulate a boost each tick while the key stays held. First build: no grace except the existing input delivery to next tick; avoid starting on landing from a held key. If jump and crouch arrive together, jump wins; do not double-transition.
3. Switch to a prebuilt low shape using the same feet origin and radius. Preserve the motor’s existing shape family per configuration; compare a consistently rounded-cylinder pair vs a consistently capsule pair on the Lab geometry rather than silently switching shape families mid-slide. Keep existing padding and instantiate once per geometry, not per frame. [Jolt 5.3.0 SetShape](https://github.com/jrouwe/JoltPhysics/blob/v5.3.0/Jolt/Physics/Character/CharacterVirtual.cpp#L1350-L1385) performs a penetration check on the proposed shape and returns false without swapping when blocked if given a finite tolerance. [The pinned Jolt sample](https://github.com/jrouwe/JoltPhysics/blob/v5.3.0/Samples/Tests/Character/CharacterVirtualTest.cpp#L161-L170) updates the optional inner body only after a successful swap. Birch’s current character setup doesn't provide one; if a later actor uses one, update it too. Never disable the collision check by passing an infinite threshold for normal recovery. Refresh active support and explicitly test a dynamic overhead obstacle, sensors, seams and convex edges.
4. Slide on actual ground tangent. Use support-relative incoming velocity, preserve its magnitude on entry except projection and caps; subtract drag in m/s² times dt; limited analog steering rotates direction, not speed. Restore support velocity once when sending movement if there's a platform; treat a moving floor or an unresolved support source as a dedicated test before enabling this on moving platforms. Run Jolt sweep and existing World readiness guard before/after as today. In the Lab slide branch start with no uphill stair assist and a small, explicit floor snap, e.g. 0.05–0.08 m, only for supported downward transitions; no snap on takeoff or water, no crossing unloaded terrain. A full walking stair assist can make a slide bolt up a one-voxel wall. A steep normal or short loss of support cannot grant downward acceleration as if still grounded.
5. End on slow speed, timeout, water, loss of support, blocked forward travel, or a jump. On jump use the existing vertical launch and preserve the clipped planar takeoff momentum **once**, not desired sprint velocity; existing air steering can then act. Keep the low shape if standing is blocked, continue low movement safely, retry standing against the current collision at a fixed tick. For the first profile, auto-stand at slide end when clear unless still intentionally crouched; no airborne re-entry. Timers stop/reset correctly on death, explicit reset or teleport; verify destination with intended shape and leave state unchanged if rejected. Keep normal jumping, coyote/jump buffers and swim behavior for opt-out worlds.
6. Publish pose, transition and resolved displacement after collision. A short F3 line should show state/stance, support angle, speed, ticks left, and whether standing is blocked. Use actual stance/distance for camera and footstep behavior; no sprint bob or repeated footsteps through a slide. Separate optional camera/FOV effects from the physics acceptance test. Run input replay at several render rates, but do not claim cross-machine bitwise determinism or implement prediction now.

When downward help is being evaluated, compute the grounded term from `g_t = g - n*dot(g,n)` for unit walkable support normal n. Avoid applying it on top of a solver branch that already contributes the same downhill acceleration. [Jolt’s ExtendedUpdate](https://github.com/jrouwe/JoltPhysics/blob/v5.3.0/Jolt/Physics/Character/CharacterVirtual.cpp#L1556-L1596) treats snap and stairs as separate operations; don’t patch those globally. Prove actual slope behavior against the control and trace requested vs resolved speed. Start with no added downhill acceleration and add a scaled term only if the ramp feels dead; if enabled, test 0.5× before full game gravity. Never earn acceleration by holding crouch at a stair seam.

## An executed, deliberately simple tuning check

I ran a one-dimensional fixed-tick model using constant deceleration and a collinear slope term `24*sin(angle)*scale` (positive downhill). Initial speed 10.15 m/s, exit below 4 m/s or at 0.85 s, cap 14 m/s. Integrated displacement by trapezoids with interpolated threshold crossing. Same rounded results at 60, 120 and 240 Hz for these uncapped tracks. This is a law/tuning check, **not** a Jolt run, a native frame-time benchmark, or the final feel.

| Slope along travel | Time, full term | Distance along plane, full term | Exit speed, full term | Distance, half term |
|---|---:|---:|---:|---:|
| 20° uphill | 0.404 s | 2.861 m | 4.000 m/s | 3.918 m |
| 10° uphill | 0.551 s | 3.896 m | 4.000 m/s | 4.790 m |
| Flat | 0.850 s | 6.099 m | 4.200 m/s | 6.099 m |
| 10° downhill | 0.850 s | 7.604 m | 7.742 m/s | 6.852 m |
| 20° downhill | 0.850 s | 9.064 m | 11.177 m/s | 7.581 m |

A flat slide at the minimum entry speed (8.12 m/s) exits after 0.589 s and 3.567 m. Flat full-sprint distance follows `10.15*.85 - 0.5*7*.85² = 6.099 m`. Full tangent gravity starts **accelerating** the slide beyond 16.96° downhill, before the existing 45° generic climb limit. That's why I wouldn't turn on a full slope boost by default. At the cap, intended travel is 0.117 m per native tick versus 0.467 m at 30 Hz, longer than one voxel; never replace a swept guard with an end-point readiness test. The numbers are knobs to test, not a balance promise.

I also enumerated a three-tick model with entry, support, exit and clearance bits (4,096 traces). It found 504 tick choices where exit still had to keep the low shape. This is a state-machine counterexample to automatic stand-on-exit, not a probability of getting stuck. Reproduce by treating an active slide exit as ending locomotion first and checking clearance separately on each tick before changing stance.

## Geometry and release gates

For 0.4.7, and not the 0.4.6 item/hitbox release:

- **API gate:** one low-stance resize and a pure movement-law function with offline tests. No caller-specific if-Peaceful logic in physics. Empty profile changes none of the legacy windows. Replay standing run, step-up, jumping, wading/swimming and an editable seam with slide absent; compare old/new traces. Capability may differ per game, actor or test profile.
- **Contact gate:** use a small authored continuous triangle ramp and landing strip in the Lab, with matching visual and physics geometry. A smoothed block mesh is not collision. Avoid changing the block storage format or making all voxel silhouettes into ramps. The shipped terrain path already accepts SectionMesh-based Jolt collision; prototype with a bounded authored ramp fixture, not a second production terrain system. Compare flat, uphill and downhill, wall/corner, a one-voxel step, a ledge, and a low tunnel: e.g. 1.30 m clear with a 1.05 m low body and 1.80 m stand body, with margins tested. Sprint, slide, slow to a stop while still under the roof, then leave it. Assert no skipped ceiling, penetration recovery pop, lost ground, up-step speed gain or stop/start oscillation.
- **World gate:** cross a real column boundary at speed, angle the guard along the loaded side, and force a neighboring collider to finish late. Test a slide passing under a terrain edit that becomes overhead before recovery, plus an occupied placement at the current feet. Use the established edit/physics boundary, not a global fence, and don't equate visible terrain with collision readiness. If active-footprint support is not ready, preserve safe behavior rather than advancing through it.
- **Feel gate:** two configurations in one Lab lane. Flat sprint slide/jump should feel responsive with no boost on entry, no hard snap on exit, and intelligible loss of speed when hitting a wall. Keep ramp pull/steering, camera smoothing and audio independently adjustable. Play it live on keyboard and controller, inspect same-input repeatability and F3, then enable only where desired. Don't ship chain boosts, wall runs, world ladders or changes to Peaceful Realm in this slice.

**Build order:** foot-anchored stance + clearance test → opt-in motor/state and telemetry → input and camera/held visuals → Lab fixtures and honest live tune. The shape/contact work is the engineering risk. The drag curve is comparatively cheap to retune. No game code or build changed for this research.
