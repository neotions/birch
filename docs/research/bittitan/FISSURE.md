# FISSURE

**Bit Titans · Earth · Domination · Design proposal**

> **Status update (BitTitan 0.20.3, `main` @ `6fc902ca`):** Historical blockout proposal. Shipped `games/bittitan/fissure.hpp` diverges in geometry, height, and ceiling; `flight::dart.ceiling` uses global `bittitan::fighterCeiling` (`350 m`), below `flight::goliath.ceiling` (`450 m`) and Fissure's drones (`420 m`). See [issue #26](https://github.com/neotions/birch/issues/26).

A pilot leaves a snow-covered catwalk. A few seconds later a Dart crosses **under** their boots. Through a break in the cloud they see Titans fighting on the bridge. They can land behind that fight or clear the railing and keep falling toward the lights of the wet dock, another 400 metres down.

![The corvette hanging beneath the bridge in a Patagonian fjord](../../../output/imagegen/fissure/01-ship-lift.png)

## Why the fight is here

During the Secession War, the Earth Expeditionary Force requisitioned a civilian rescue yard in Chilean Patagonia. The mountain shelters workshops where ships arrive by sea. A cliff hoist brings them up to the bridge for fitting out, clear of the narrow channel and passing traffic. Above it, the old tracking station still answers distress calls from the Earth–Mars corridor.

The **Petrel** used to tow stranded vessels home to Heaven, the transit habitat in *Heavenfall*. Earth has fitted it with boarding clamps to enforce the blockade of Mars. The Martian Colonial Defense Force has landed on the eastern flight deck to seize it before it leaves. The yard crew hit the emergency brake halfway through the lift.

The first thing a pilot sees inside the ship is a row of empty rescue berths. Through the next door, the same rails now carry boarding gear. The ship, raid and yard are proposed story links. They leave the outcome and timing of *Heavenfall* open.

## Three crossings, two shortcuts

Open the [interactive cutaway](fissure-section.html) in a browser to compare Titan routes, pilot descents and habitats.

Preserve [Domination](../../../games/bittitan/README.md#domination) with 12 pilots a side, six walker chassis, aircraft, grunts and drones. Five equal flags, 12 m capture radius, one point per held flag every five seconds, first to 600. Keep Earth gravity. The two spawns sit **halfway up** opposite walls. Neither team has to take the bridge to reach high or low ground.

```text
                    LOOKING IN FROM THE CHANNEL
       West                                              East
+808 m       crest trench ────── B  CROWN ────── de-icing shed
                 ╲          │                 │          ╱
+608 m            ╲         ├── falls gallery ┤         ╱
                   ╲        │                 │        ╱
+408 m   Earth ─ A  INTAKE ─┼── C  CROSSHEAD ─┼─ DISPATCH  E ─ Mars
                   ╱        │    undertruss   │        ╲
+208 m            ╱         ├───── Petrel ────┤         ╲
                 ╱          │                 │          ╲
  +8 m       shore cut ───────── D  TIDE DOCK ─────── pump hall
   0 m  ~~~~~~~~~~~~~~~~~~~~~ tidal water ~~~~~~~~~~~~~~~~~~~~~

       Slopes = protected inclines       Verticals = exposed cage lines
```

Local coordinates below are **x / y / z** in metres. Positive x runs east, y rises from design sea level and positive z points toward the channel. These are blockout dimensions. The concept paintings show mood and scale.

| Flag | Centre | How the fight works |
| --- | --- | --- |
| **A · Intake** | −212 / 408 / 0 | A split penstock feeds two turbine bays. A Titan can reverse behind either drum. A pilot can cross a grated screen over the intake, slip through the valve room and emerge at the opposite bay. |
| **B · Crown** | 0 / 808 / −80 | Fight in a horseshoe cut below a single tracking dish. A snow trench and a heated service shed approach the ring from different faces. The cliff brow hides both homes. Anyone seeking a view of C must leave cover and the ring. |
| **C · Crosshead** | 0 / 408 / 0 | Two offset winch housings divide a 36 m wide bridge into opposing bends. Walkers can pass on either side. Pilots can drop 12 m into the truss, wall-run past the stalemate and climb through a maintenance hatch behind it. Only the top deck captures. |
| **D · Tide Dock** | 0 / 8 / +80 | The point sits on the dry sill between two wet pens. A sliding blast door parked half open blocks fire down the pier. A west shore path and an east pump trench bring pilots out behind separate bollards. Both sides get a covered Titan exit. |
| **E · Dispatch** | +212 / 408 / 0 | A rescue hangar opens onto the seized apron. A wing jig splits the floor. Pilots can vault the baggage belt to a glazed crew room or leave through the cable cellar. A captured tug screens the open approach. |

**Opening split.** Put staging at x = ±300, y = 408, z = 0, behind two turns in solid rock. Send two pilots to secure home, four across the bridge and three to each incline. Each spawn has three separate exits. The inclines branch before the home ring. Keep landing doors out of sight of the ring and give each a second way out. The first opposing silhouettes should appear at a winch, a snow berm or the mouth of a pen.

**Outer route for a full squad.** On each wall, two protected rail inclines leave x = ±236 at z = −32 and +32. The upper car heads to x = ±88 at B's grade and depth, the lower to x = ±88 at D's. Aim for a 10 s ride and at most 4 s to board during the opening. Stage the first cars for both teams together. Plan 16 × 22 m platforms, 12 m clear height and separate boarding and disembarking pockets. Test two Sledges passing with infantry. No parked walker can hold a door open.

**First contact estimate.** At 10.72 m/s the direct line to C's ring is 288 m or 26.9 s. Either incline has about 72 m to the car and 76 m from its landing to the ring. Including the ride and 0–4 s waiting gives 23.8–27.8 s. These are straight runs at speed, excluding turns, acceleration, combat and queues. Time the two protected spawn bends separately on each side.

**Inner route for a reversal.** At either bridge abutment (x = ±92), exposed maintenance cages rise or descend in 200 m legs. They serve all five levels. Allow through rides, a short stop for transfers and two shielded exits on each landing. Target 5 s per leg plus a 2 s intermediate stop. The blast doors of the outer line and the open cages face different directions. A squad forced off C can switch walls behind the waterfall at +608 or through the Petrel at +208. Both crossovers take pilots. Walkers can ride through and must cross at B, C or D. Keep the Petrel locked to its cradle for the round so its interior is dependable.

**When the fight stalls.** If Earth holds A and C and Mars holds D and E, Mars can take B via the east incline. Earth can counter by sending an occupied walker up the west cage while two pilots cross behind the falls and climb the east cage into the back of the shed. If Mars leaves D empty to defend B, a pilot can make the entire descent in one move. The highest point earns one flag's worth of score.

![Looking down the full drop from the Crown](../../../output/imagegen/fissure/03-the-drop.png)

## The drop

Cut two launch paths into the same snowy lip near x = ±52, z = −28. A short stepped exit points at C's recessed side deck. A straight run along an orange beam aims **past** the bridge at a 24 m deep catch apron centred on z = +52 outside D. Put the ship inland of the dive, its long axis across the fjord at z = −50. Preserve two open corridors through the airspace, clear of wires and crane sweeps. Keep the landing pockets outside capture range, with waist-high stone or machinery between arriving pilots and defenders.

**Run for C, sprint for D.** Under the [pilot motor's](../../../games/bittitan/game.cpp) 29 m/s² gravity a fall with zero initial vertical speed takes about 5.25 s over 400 m and 7.43 s over 800 m. Aim for a long enough run-up to choose the destination by feel before stepping off.

In a separate 60 Hz arithmetic check, start at y = 808, z = −28 and subtract 29/60 from vertical speed before each position update. Hold horizontal speed constant. Check the pilot's 0.36 m radius against the deck from z = −18 to +18 and the lower apron from +40 to +64. The following estimates ignore air steering, weapon handling, collision response and obstructions. Replay with actual input before setting the final edges.

| Approach | z at bridge height, tick 315 | z at dock height, tick 446 |
| --- | --- | --- |
| Normal run, 6.85 m/s | +8.0 m, lands on C's deck | — |
| 90% sprint | +22.7 m, clears edge | +43.7 m |
| Sprint, 6.85 × 1.565 m/s | +28.3 m, clears edge | +51.7 m |
| 110% sprint | +33.9 m, clears edge | +59.7 m |

The last 46 m of the long drop takes about 13 ticks at 60 Hz. Make the landing work without a last-second grapple. Recess catch beams to the sides of the descent for players who want to swing into the truss. A missed landing needs a visible recovery shelf or a quick return to play. Keep walkers on rail routes for fast descents. At the current 10.5 m/s cushioned fall limit, even 400 m would cost a walker at least 38 s of ordinary unpowered descent.

**What the fighter sees.** Reserve the channel out to z = +660 for turning, with a clear basin at least 640 m across. Test the Goliath's 224 m radius orbit around x = 0, z = +380, safely seaward of the bridge in plan. Cut a lateral flight path beneath C, above the Petrel and between the two cage lines. A Dart banking into this slot should see the same paired lights a pilot sees on the fall. Test the wings and chase camera separately at the tightest turn.

## The place before the base

Use a fictional side inlet of **Bahía Pía, Cordillera Darwin, Tierra del Fuego, Chile**. The reference is the wet southern flank of the range facing the Beagle Channel. Compress the distances and invent the shipyard. The glacier belongs in the next arm, visible between the walls on the way down. The painted vertical rock ribs need more folding, polished faces and broken seams in the blockout. [CONAF describes this setting](https://www.conaf.cl/parque_nacionales/parque-nacional-alberto-de-agostini/). [Field observations at Pía](https://www.scielo.cl/scielo.php?script=sci_arttext&pid=S0718-686X2015000100011) identify old ice margins and moraine ridges.

![A pilot’s way around the tidal pen](../../../output/imagegen/fissure/02-tide-path.png)

**Give the first 120 m of shoreline the attention of Hazardous Realm's trail.** A player walking toward D should be able to follow fresh water uphill by sight and sound. In reverse, the sound of the chain tells them where the dock begins before they see the hangar.

| Distance along the west footpath | Detail at walking speed | What it does in a fight |
| --- | --- | --- |
| 0–25 m · Old bank | Crooked evergreen coigüe de Magallanes and ñirre grow on sheltered soil. Leaf litter clogs a concrete drain. A cable has rubbed the bark off one lower branch. | A low crown masks the exit from above. Keep the path clear around two big collision trunks. |
| 25–50 m · Cut in the moraine | A thin stream splits around a lodged boulder. Wet moss occupies the splash side. Small round *Gunnera magellanica* leaves gather on settled soil. | The boulder breaks fire from the pen. A short wall-run skips the stream bend, exposing the pilot against the sky. |
| 50–85 m · Old ice line | Forest ends abruptly. Scraped folds of dark rock hold patches of pale lichen. Across the inlet, thin strips of trees pick out cracks that retain soil. | Two parallel rock ribs offer a low protected cut and a higher firing shelf. They meet at the service wall. |
| 85–105 m · Tidal steps | Wet red *Mazzaella laminarioides* hangs off low cobbles. A dark high-water seam runs across rock and concrete. Grey-green meltwater curls around a fender. | The dry path stays above the tide. A steel chain rattles under the pier. Paired mooring blocks give a last safe look into the dock. |
| 105–120 m · Pen door | Salt scars fade up the wall. A lifebuoy, drying gloves and fresh orange cable sleeves lead to the work lights. A tug cradle still has the Petrel's old rescue paint on it. | A pilot can enter under the service stair or turn along the apron. Metal footfalls reveal the final push. |

The palette follows [vegetation succession at Pía](https://journals.plos.org/plosone/article?id=10.1371%2Fjournal.pone.0096081), [a western Beagle Channel shore survey, figures 4a and 5a](https://www.scielo.cl/scielo.php?script=sci_arttext&pid=S0718-686X2024000100301) and [measurements of Pía's glacial discharge](https://www.centroideal.cl/wp-content/uploads/2019/08/Giesecke-et-al-progress-in-Oceanography-2019-en-prensa.pdf). Ground age, shelter, water and soil depth govern the patches. The trail compresses several habitats into one walk. Its distances and all elevation bands are authored.

**Follow the water up.** On the exposed eastern slope, leave polished rock where the west has trees. At +208 the hull drips into empty air. At +408 a crosswind blows spray through the bridge grating and leaves the sheltered face dry. At +608 the gallery ducks behind the fall. The roar falls away inside a dogleg cut into the rock. At +808 black windward stone alternates with pockets of drifted snow. The dish motors tick as their load changes. Use a break in a passing squall to light the summit while the dock is still wet. Keep cloud on the far wall and clear the combat lanes.

**One recognizable event.** The Petrel's distress beacon wakes. A pair of lights sweeps up the wall past C and the summit dish turns to answer. The same two-tone rescue call plays once in the warm dispatch room and again, thin and delayed, in the open air. Keep collisions, routes, visibility and score unchanged.

## What to prove in Birch

Start with the [Bit Titans arena](../../../games/bittitan/arena.hpp) and native host. Hazardous Realm's [placement rules](../../../games/birch_demo/hazardous_realm.cpp), [surface restraint](../../../games/birch_demo/textures/README.md) and [positional sound](../../../games/birch_demo/hazard_soundscape.hpp) are the reference. Its demo world provider and streaming budgets do not directly apply to a Bit Titans match.

1. **Build a playable section with full height first.** Keep both walls, a rough bridge, all five capture floors, two exits per landing and the full west shore walk. Test both drops, an early grapple and a miss. Capture only within 3 m vertically of each flag floor. Reject the truss, the Petrel, passing cars and aircraft. Trace a real flight under C and a ground fight above it in the same match.
2. **Move occupied walkers.** [Downtown lift boarding](../../../games/bittitan/game.cpp) is specific to pilots. Author the stops and approach links in Bit Titans. The host must validate the rider, reserve exit space and handle death, a blocked landing, disconnect and rejoin in motion. Prove a bot, a grunt and a human in a Sledge can all change levels. Add a reusable Birch transport capability only if the existing motor and collision queries cannot support safe rides.
3. **Give air units room.** The [Dart and Goliath](../../../games/bittitan/harbor_flight.hpp) use world ceilings of 350 and 450 m. [Drone spawning](../../../games/bittitan/air_npcs.inc) assumes clear sky at 400 m. Try a map-specific 980 m upper flight bound with separate low and high approach paths, an unobstructed orbit out over the channel, and local patrol heights. Verify [air control](../../../games/bittitan/domination_air.inc) over each flag and no credit on another floor. Check full-height ejects, drone retries and grapple anchors against the [compact coordinate range](../../../games/bittitan/basin.cpp) of −1024 to +1023.96875 m. A ceiling alone cannot guarantee every transmitted position fits.
4. **Pick the right surface.** [Drops](../../../games/bittitan/domination.inc) compare against one ground height and probe 450 m down. [Strikes](../../../games/bittitan/titan_abilities.inc) currently start at y = 550. Check the actual approach from clear sky and reject buried bays. Keep a legal open delivery apron near each flag. Test two actors directly above each other, a blocked drop, a strike on the crest, and cover beneath both bridge and ship.
5. **Measure detail separately from combat.** Author the visible rocks, major trunks, cover and grapple beams once for host and client. Thin only small nonblocking detail with distance. Replay the shore walk, summit dive and fighter pass cold and warm at three densities. Compare memory, frame p95/p99 and worst frame, upload bytes, visibility and collision against the same route with sparse vegetation. Recheck an existing map with its original gravity, flight limits and lifts.

The first decision after playtesting is whether the high and low routes see as much action as C. Record first contact and time spent waiting for transport by side. If teams queue or stay on the bridge, move the boarding points or change departures before reducing the relief.

**Evidence scope.** Design and source inspection only. No playable Fissure build, terrain survey, measured traversal, renderer budget or multiplayer result. The existing Windows Release binaries passed the eight Hazardous Realm cases plus Bit Titans motion and airspace with `ctest --preset windows-release -R '^(HazardousRealm\.|bittitan_(airspace|motion)$)' --output-on-failure`. [Concept art and generation prompts](../../../output/imagegen/fissure/prompts.md).
