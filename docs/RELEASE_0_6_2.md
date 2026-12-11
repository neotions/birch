# Birch 0.6.2 / Dangerous Cavern 0.3.1

Co-op presentation and netcode pass. **Local build, not published.** Evidence is
separated below into shipped, measured, proposed and untested; nothing here
certifies interactive play.

## What changed

### One presentation for solo and co-op
Solo and co-op are the same game; they differ only in where the facts come from.
Before this pass each mode had its own presentation class
(`CavernSessionRuntime`, `CampaignPresentation`), so every feature had to be built
twice and was easy to miss in one (music, the wand impact burst and the R-ability
display were absent from co-op).

- `games/dangerous_cavern/cavern_presentation.hpp`: `CavernPresentation` draws and
  plays what the player sees and hears, from a plain `CavernView`.
- Each mode builds a `CavernView` (solo from the live game, co-op from the host's
  snapshot). Every field is `Required<T>`: a producer that omits one **fails to
  compile** (verified: removing one field from co-op gives error C2440).
- `scripts/check_cavern_presentation.py` (CTest `cavern_presentation_unity`)
  classifies every adapter hook. A hook implemented in both modes that is neither
  a thin hand-off nor listed with a reason fails the check.

Unified so far: music, class-ability badge and timers, Flux Ward, wand impact
bursts, death overlay, bow aim zoom, sword glow, off-hand shield, primary mouse
button, clouds. **Still duplicated (tracked, not finished):** enemy attack effects,
world props, enemy bars / cast bar / hit numbers, descent landmarks, other players'
bodies and pickups, enemy models. Solo-only so far: bag shield line, held-item
stats panel, enemy status effects. These are listed as `OPEN` in the script.

### Netcode (Cavern client and host; engine additions are generic)
- **Movement:** the client predicts the local player with Birch's own motor and
  collision, one `InputFrame` per 120 Hz tick; the host applies each in order and
  returns its pose with the last applied sequence. A disagreement restores the host
  sample, replays unacknowledged input, and eases the difference out (80 ms).
- **Others:** remote players and enemies are interpolated about 42 ms behind the
  newest snapshot; bolts and arrows follow the host's exact ballistic path.
- **Weapon windup** starts on click and is cancelled if the host refuses. Nothing
  is spent or hit locally.
- **Host pacing:** a high-resolution timer holds 120 Hz; snapshots at 60 Hz.
- **Wire versions:** public view v4, owner view v5, inputs v2. A client and a
  host from different builds refuse each other; rebuild both together.

Authority is unchanged: the host decides every cast, hit, resource, loot and XP.

### Engine additions (no game vocabulary)
`MotorState` and `CharacterMotor::state()/restore()`; `WorldPlay::actor_motion()` /
`restore_actor_motion()`; `acceleration` and `actor` on `GameProjectileView`;
`birch::net::HostTickPacer`; a `StandaloneReplica::predict()` hook; replica trace
columns. No existing engine networking file was modified.

## Evidence

| Claim | Evidence | Level |
| --- | --- | --- |
| Motor restore + replay reproduces the uninterrupted motor (slide, jump) and rejects blocked or non-finite samples | `physics_tests` `restore_replays_identically` | local verified |
| Wire formats round-trip and reject bad values | `cavern_campaign_network_tests` | local verified |
| Host applies R end to end, spends mana, arms the ward, owner only | same suite | local verified |
| Remote interpolation, teleport snap, projectile path equals host integration | same suite | local verified |
| A producer missing a `CavernView` field does not compile | one-off compile with a field removed | local verified |
| Hook duplication is detected | script run with a hook re-implemented | local verified |
| Co-op feels smooth, music plays, wand burst shows, R shows the ward | none | **untested** |
| Prediction reconcile step against a live host | none (only its motor primitive is tested) | **untested** |
| Frame pacing / snapshot cadence with the high-resolution timer | none since the change | **untested** |

Ran this pass: compile of the game, host and tests; `physics_tests`;
`cavern_campaign_network_tests`; `cavern_campaign_bootstrap`;
`check_cavern_presentation.py`. **Not run:** `dangerous_cavern_tests`,
`dangerous_realm_tests`, `animation_tests` after the final presentation refactor, any
live window, packaging.

## Known limits
- **Test fragility (found, not fixed):** `CavernCampaign.TwoSocketsUseTheAuthoredDescentAndKeepItsProgress`
  walks two players along a narrow route with a closed-loop controller, and its
  result depends on the exact tick it starts on. Adding 3, 8, 13 or 40 idle ticks
  before it gave fail, pass, fail, pass. It is unchanged here and passes as
  written; the R-ability check lives in its own test so it can't disturb that
  timeline. Why a different start tick makes the second player leave the route
  (the harness controller, or something a real player could also hit) is not
  determined.
- Speed and jump buffs are not replicated to the client, so prediction may correct
  steadily under a buff.
- Prediction is off while mounted (zipline) and during travel.
- The bolt appears when the host launches it; the hand and cast bar react at once.
- Another player's Flux Ward is not drawn (only the viewer's own).
- The wand impact is shown to every player in the area; it is cosmetic.
- `app/world_settings.hpp` contains `cavernWarriorLeftHanded`, a game setting in the
  shared host. It predates this pass and is unchanged.
