# FPS Bible

## 1. Trust the sight

An experienced player should be able to call a miss. If I pulled down too far,
I should see that mistake. If I put the sight back on a bolt in the wall and
lift my mouse, the sight should stay on that bolt. If I fire again before the
gun settles, I should be able to predict where that round starts.

That is the quality bar for Bit Titans. Make recoil worth learning. Give guns
weight, let the action cycle, let a heavy weapon kick hard. A player who
masters those movements should be able to rely on them during a fight.
An error that only a practiced player notices at full speed still counts.

### What to watch for

In [Enders’ Battlefield 2042 demonstration](https://www.youtube.com/watch?v=2RH6lEDshzk&t=48s),
a fixed mark at screen center gives the moving sight an independent reference.
Three moments make useful tests for our own game.

* [2:12](https://www.youtube.com/watch?v=2RH6lEDshzk&t=132s) — Watch the red
  dot during a fast pull-down. Check the trip back to the target as carefully
  as the initial kick.
* [3:08](https://www.youtube.com/watch?v=2RH6lEDshzk&t=188s) and
  [4:22](https://www.youtube.com/watch?v=2RH6lEDshzk&t=262s) — Tap a pistol
  rapidly, then track sideways through a rifle burst. Watch the front post,
  rear sight, hands and camera independently. Check both axes.
* [6:43](https://www.youtube.com/watch?v=2RH6lEDshzk&t=403s) — Keep tracking
  after releasing fire. A sense of resistance or a second movement after
  correcting recoil deserves a frame-by-frame check.

An overlay reveals where the sight was drawn. Establish where a round went
separately, using the simulation's launch and contact data. A video alone
cannot establish what a server resolved.

Our Sniper showed why the middle of the animation matters. Its reticle is
etched into the scope mesh. The rifle looked right at rest and on the firing
frame. As the pilot worked the bolt, the receiver still rotated around the
shoulder with the scope fully raised. The world stayed under the true center
while the dot moved away. Keeping the bolt and hand animation and removing
that rotation once the scope seats fixes the cause. Drawing another dot over
the moving glass would leave two conflicting aiming references.

### Bit Titans pilot rules

1. **One point of aim.** In first person, the center of the viewport is the
   camera's forward ray. Once seated, the red dot, front post tip or optical
   center belongs there throughout recoil, cycling, movement and recovery.
   Move the slide, bolt, hands and receiver along the sight line. During a
   switch, reload or throw, keep the aiming reference readable until the
   existing hip crosshair takes over.
2. **Use the player's last correction.** Preview unconsumed look input between
   simulation ticks. Apply it once at the fixed step. On each axis, opposing
   input cancels the corresponding amount of visible kick. Excess travel
   changes resting aim. With no correction, the gun still settles on its own.
   A pitch stop must never let recoil flip the view.
3. **Launch first.** Resolve each accepted round from the current aim after
   input and movement. Then recover the outstanding kick and add the new
   impulse. Repeat for every round of a burst. A rejected shot adds no kick.
   Later camera movement cannot steer a round already in flight.
4. **Explain the impact.** The sight picks an aim point. An offset muzzle can
   meet cover on the way there. Check the actual muzzle path before calling
   a miss a registration bug. The Model 2097 centers its pellet pattern on
   the eye ray. Account for authored spread, flight time, drop and movement
   of the target. A tracer is presentation. The host resolves contact.
5. **Preserve order online.** Pulling down and then pushing back up can give
   zero net mouse motion while fully canceling kick. Preserve that order when
   packets arrive together. Replay pending turns against the recoil in the
   same authoritative snapshot, for the same controlled body. An acknowledgment
   must never apply the correction twice.

### The range drill

Pick a small stationary feature against a high-contrast background. Capture
the whole viewport. Mark its geometric center **on the recording**. Start
at the normal FOV, repeat at 55° and 100°, then repeat at a different aspect
ratio. Narrow FOV makes small angular errors easier to see. Changing FOV
should never be the player's workaround.

| Run | Watch for | Fail the change if |
| --- | --- | --- |
| Hold aim with the Sniper from first shot through the next ready frame | Etched point, both scope collars and bolt at mid-stroke | The glass gives a false point of aim even for one frame |
| Tap the Pistol five times, then correct half, all and more than the kick in separate runs | Front post and final resting point after the mouse stops | Recovery repeats a correction or eats the extra movement |
| Hold the AR, reverse horizontal tracking, then fire the F-303B | Last displayed aim, current input and each launch, including rounds two and three | An unshown recovery step changes the launch angle |
| Peek around cover, then repeat in clear air | Eye ray, muzzle obstruction, projectile sweep and hit confirmation | A shot crosses solid cover or a miss awards a hit |
| Switch optics, throw, slide and aim again | The moment the hip mark hands off to the sight and back | The aiming reference disappears, doubles or drifts |
| Repeat with a delayed snapshot and a quick reversal | Local preview, server step and acknowledged view | A correction is replayed, lost or transferred to a new body |

Repeat with mouse and controller, at low and high render rates, and with
uneven frame times. Record the build, weapon, viewport, FOV, input sequence,
frame rate and network conditions. Save the first failing frame and the
surrounding ticks. A convincing idle screenshot cannot clear a cycling bug.

### Automated checks and their limits

After the [Windows build](DEVELOPMENT.md#bit-titans), run these from the checkout root.

```powershell
& build/windows-release/Release/bittitan.exe --check
& build/windows-release/Release/bittitan.exe --playtest artifacts/bittitan-pilot
& build/windows-release/Release/bittitan_host.exe --turn-check
& build/windows-release/Release/bittitan_host.exe --pilot-check
```

* [Pilot aim replay](../games/bittitan/game_checks.cpp) measures the Sniper
  dot's bounding-box center on the submitted foreground geometry. Allow at
  most half a pixel of radial error. Check every tick of the bolt cycle at
  1920 × 1080 and the middle of the cycle at 801 × 601. The Pistol correction,
  three-round F-303B burst and 12-round AR tracking checks compare unit
  direction vectors with a distance tolerance of 0.0001.
* [SDL replay](../games/bittitan/controls_checks.cpp) exercises actual input
  handling. The playtest also saves `sniper-aimed-bolt.bmp` for visual review.
* [Turn replay](../games/bittitan/snapshot_checks.inc) controls packet order
  around an acknowledgment. The [pilot checks](../games/bittitan/domination_checks.inc)
  cover damage, timing, cover and hit regions.

These checks sample particular weapons and situations. Geometry checks
cannot measure display latency, a controller's feel or the visibility of a
sight against a busy scene. Keep those in the hands-on pass. Aircraft,
chase cameras and independently aimed turrets need their own tests.
