# Bit Titans · Piston and Mule

**Design proposal.** The transport name, timings and damage values are starting points for playtests.
This plan makes no changes to the current release.

You hear a truck's air brakes, then steel ramps hitting pavement. A **Piston**
rolls down the back of the **Mule**. Grunts jog past it. Its camera turns
to follow a pilot on the viaduct. The heavy gun takes another beat to catch
up. One shot rocks the chassis back on its tracks.

The U.S. Army has tested a [remotely operated cannon on a robotic vehicle](https://www.army.mil/article/249105/devcom_engineers_test_rcv_m_at_fort_dix)
and demonstrated [driverless cargo trucks](https://www.army.mil/article/128561/Unmanned_vehicle_demo_showcases_leap_ahead_technology).
Those are separate precedents. The paired vehicle design below is fictional.

## Piston · four-point tracked gun carrier

Picture a compact industrial crawler with a hull about waist high. Two wide
rubber tracks flank a flat deck. A squat remote turret carries a heavy
cannon. A small camera head pivots independently above it. Give it scuffed
team paint, tow eyes, a whip aerial and a ribbed rear radiator. No crew
compartment. In the fiction an operator supervises it remotely. In play
the host runs it without using a pilot seat.

- **Advance.** Creep along at 2 m/s in combat. Follow the squad down broad
  streets, stopping at corners to cover crossings. On maps without grunts,
  guard a lane. Hold position when a pilot escapes onto a roof or indoors.
- **Acquire.** The camera follows a visible threat within 45 m. The turret
  turns at up to 35 degrees per second. Stop the tracks and let the gun
  settle for one second. Freeze aim for the final half-second. A pilot
  crossing close to the hull can outrun the barrel. Respect cover, smoke,
  cloak and spawn protection.
- **Fire.** Fire one shell for 75 damage to infantry or 350 to a Titan on
  a direct hit. No splash. The barrel slides back, dust kicks out sideways
  and the suspension rebounds. Give the shot a deep crack followed by the
  clunk of the next round loading. Wait three seconds before aiming again.
- **Flank.** The rear radiator takes double small-arms damage at all times.
  A pilot can bait a shot from cover and use the reload to get behind it.
- **Destroy.** Start with 600 hull, no shield or Last Stand. Accept normal
  pilot body damage and anti-Titan direct damage. At close range that takes
  24 XM64 body hits, 12 radiator hits, two Charge Rifle hits or one
  direct rocket. Check these against the [weapon tables](../../../games/bittitan/README.md).

## Mule · dedicated heavy transport

Give each team one unarmed eight-wheel flatbed with an armored cab,
hydraulic ramps and two Pistons secured nose-to-tail facing the rear.
Players can count the cargo from a rooftop. The truck handles the long
drive so the crawlers can stay slow. Keep grunt VTOL and drone carrier
schedules independent.

1. Launch both teams' first sorties 60 seconds into live play. Allow at
   most two Pistons per team, counting reserved cargo. Refill vacant slots
   no sooner than 90 seconds after the previous launch and only after the
   Mule has returned or completed its wreck cooldown. Never queue extra waves.
2. Aim for a 20-second drive to a friendly turnout within 30 m of a useful
   firing position. Check turning clearance, the ramp footprint and the
   return route. Keep clear of spawn exits, capture rings and lift shafts.
   Try an alternate turnout if blocked, then withdraw with remaining cargo.
3. Lower the ramps. Roll the rear Piston off first. Release the second only
   after the first clears the ramps and at least three seconds have passed.
   Each becomes a combatant when both tracks clear the ramp on safe ground.
   The Mule raises the ramps and heads home.
4. Start with 3,500 hull under steel armor and use the [existing transport
   rewards](../../../games/bittitan/transports.inc). EMP stalls the drive
   and ramp controls for five seconds. Resolve
   lethal damage before ramp clearance on the same tick. Lost cargo awards zero.
   A delivered Piston survives its hauler. The empty Mule remains vulnerable.

## How each mode uses the pair

| Mode | Encounter and scoring |
| --- | --- |
| Domination | Stage near a secure friendly flag or at base. Guard approaches. Pistons neither capture nor contest. Killing one earns 4 personal points and normal deployment meter credit. Only flags earn team points. |
| Team Deathmatch | Approach from base and patrol the middle lanes. Same personal reward, plus 4 team points. Destroying the Mule adds 10 team points once, including on its return. |
| Featured 24/7 | Follow the active rules above. Clear units, reservations and cooldowns between rounds. |
| Second Shift | After Orion lands at the Railhead, send one hostile ground Mule with a pair. Keep the escape sequence and free play intact. |
| Firing Range | Offer a repeatable delivery on the heavy lane. Reset clears the pair and the hauler. |
| Pilot’s Gauntlet | Offer a separate untimed intercept drill in the freight yard. Leave all 15 targets, splits and saved records alone. |
| Roam | Offer an opt-in convoy encounter. Start empty and return to an empty field when dismissed. |

Offline encounters award no account XP. Survey truck routes on Downtown,
Cinder Basin, Fissure and New Eden. Start with the Railhead on Olympus
and the Freight dock on Heavenfall. Verify both teams have a fair intercept
window and that a stopped truck leaves room for a Titan to pass. This does
not change the public map rotation.

## Implementation and playtest order

1. **Prove the duel in the range.** Author the tuning in Bit Titans and run
   the behavior in native fixed ticks. Compare a frontal attack, a flank
   and a Titan encounter. Verify a full-health pilot survives one direct
   hit and a 5 m crossing in front of the gun beats its traverse. Check that
   players can read the camera movement and reload without a new HUD label.
2. **Prove one delivery on Downtown.** The host owns reservations, release,
   damage and awards. Give Pistons stable identities separate from
   [pilot, parked Titan, grunt and drone IDs](../../../games/bittitan/domination.hpp).
   Keep the [four aircraft slots](../../../games/bittitan/transports.hpp)
   intact. Give each team a separate truck slot and share award rules.
   Update both ends of the [match protocol](../../../games/bittitan/basin.cpp)
   together and reject incompatible peers. Keep existing flight behavior.
3. **Exercise both rulesets and every route.** Schedule ground deliveries
   independently of the [aircraft guard](../../../games/bittitan/domination.inc).
   Test blocked ramps, EMP, destruction before, between and after releases,
   late joins, simultaneous winning kills and round reset. Two clients must
   agree on cargo, survivors and points. Repeat with reinforcements disabled.
4. **Compare matched rounds.** Run the Windows Release host checks
   `--transport-check`, `--domination-check`, `--eden-check` and
   `--capacity-check` with added cases for the new units. Compare full
   rounds with and without them for score share, round duration, spawn
   deaths, snapshot size and p95/p99 frame time. A full convoy is worth
   up to 18 team points in Deathmatch. If farming the return trip draws
   both teams away from combat, test a lower empty-hauler reward first.
   Play each offline encounter and repeat the ordinary Gauntlet and Roam
   starts to verify they remain undisturbed.
