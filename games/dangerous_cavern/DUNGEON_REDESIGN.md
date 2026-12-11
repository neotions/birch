# Dangerous Cavern: replacement dungeon design

Design only. This replaces the dungeon layout, not John's concept or Birch Brook.
Do not use the old dungeon pack, carve recipe, room bounds, corridor spine,
encounter anchors, or jammed-pulley puzzle as a starting point. Keep the old
instance playable until the replacement is ready. Use a new layout revision and
prevent old room/loot state from being misread as new room IDs; do not reset the
player's overworld or inventory as a shortcut.

## What the run is about

A forgotten waterworks was built into a split in the mountain. The player sees
the sealed portal door high across the split on entry, descends into the
waterworks, then climbs back above their starting height to reach it. The door
appears from two other angles so it becomes a landmark, not a minimap dot.
The old long horizontal spine is gone. Think stacked rooms around one visible
vertical landmark, not chambers connected by tubes. The main route remains
ordered and each arena has more than one useful route around its interior.

```mermaid
flowchart TB
    E["Entry balcony: see sealed portal across the split"] --> A["1 · Broken aqueduct: two paths around the piers"]
    A -->|"Zipline down across the split"| B["2 · Cistern: islands around a catch basin"]
    B -->|"Open the spillway walkway"| C["3 · Quarry: climb to the Giant's broad loop"]
    C -->|"Ride the quarry counterweight lift"| D["4 · Upper works: two elevations, reconnecting approaches"]
    D -->|"Four keys; visible return stair to entry"| P["5 · Portal chamber: empty"]
    D -. "Unlock return stair from this side" .-> E
```

Grey is a backing color, not the palette. Wet blue-green stone and amber
maintenance lights divide up the low rooms. Pale mineral ribs and low violet
light mark the return up. Keep the room shapes readable in torchlight; put
powdery cave growth in light pockets, fungi on damp shaded banks, and small
noncombat creatures away from telegraph silhouettes. Let bolts illuminate
empty space. Avoid isolated lamps on every meter of path, floor noise, and
effects that look like attack tells but aren't.

## Room and encounter plan

| Room | Shape and movement | Pressure and counterplay |
| --- | --- | --- |
| 1. Broken aqueduct | Enter on an exposed upper ledge; turn past a broken channel into a compact loop around two broad piers. Exit at a lit deck with the zipline already installed and visibly connected to the lower deck. | Night Shades keep John's orbit damage and attack. Their paths and the piers make crossing the ring a decision. One burrower teaches its directional lunge here, separated from the first shade's reveal. Superior Night Shade is the last pressure beat, not an extra species. |
| 2. Cistern | The line lands on an overlook. Walk down to three dry islands with two crossing options and broad banks for dodging. Water stays in its basin. | A rooted spore creature makes one island unsafe at a time; the Lantern Shade moves to marked firing perches and casts glowing bolts. First encounter with each is readable alone before they overlap. Superior spore creature alternates which approach it pressures rather than filling all safe ground. |
| 3. Quarry | A cut stair climbs onto a broad horseshoe around a split rock. The gap is visible but the arena itself has a connected floor, two ways around the rock, and no required Giant climb. | Cave Giant walks around the rock to reach you, plants before a directional sweep, then leaves a punish window. The Superior takes over after the first giant rather than stacking overlapping first swings. There is space to sidestep, not just backpedal. |
| 4. Upper works | Take the quarry lift into two linked terraces with short player ramps; route enemies on their own elevation unless their motor proves it can climb. A broad lower loop supports the Giant. From here you finally see the gate on your level. | The Lantern Shade makes the high angle unsafe, the Giant pressures the lower loop, and a Superior burrower punishes standing still at a single corner. Each job and tell is introduced earlier. Stagger hard attack commitments; never require taking damage to leave an otherwise valid position. |
| 5. Portal chamber | Enter from the upper bridge through the visually dominant four-key door. Large empty floor, clear footprint for a later boss, and a deliberate quiet beat. | No boss, mobs, or normal-play Ice Wand drop now. The portal remains the later entry into generated runs. |

Each of the first four rooms has a chest, one guaranteed key, and its own
independent 50% chance of one of the three eligible weapon upgrades. Every mob
family has an authored Superior somewhere in the run; Room 2 also includes a
Superior Lantern Shade on a separate pressure beat. Mandatory waves must be
represented in the encounter ledger before chest unlock. An optional route
or shortcut must not bypass a key. Leaving and returning keeps completed
chests, keys and solved traversal state; dying should not require repeating
completed rooms. A retreat resets only the live, uncleared fight, clearly,
without rerolling its rewards. Normal Play uses real class kits. Dungeon Test
keeps the full test kit without becoming the balancing baseline.

### The new puzzle

After the Cistern fight, set the control to feed the spillway wheel and open its service crossing.
A selector turns to align the feed. Pipes physically
lead from the selector to the wheel; the right alignment lights the feed
along that pipe. The now-powered wheel opens the collision-checked gate and exposes the fixed walkway. The player can see that result
from the control. A wrong turn is reversible. No hidden interactable, journal
text, special item or fighting while reading the puzzle. If the bridge needs
a new engine capability, use an existing door moving aside to expose a fixed
walkway rather than fake moving collision or put a Cavern exception in Birch.

## Behavior research and decision

- **Baseline / shipped practice.** Naughty Dog's [Human Enemy AI postmortem](https://gdcvault.com/play/1020338/The-Last-of-Us-Human)
  separates navigation, level analysis, combat and search. Epic's [StateTree](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-state-tree-in-unreal-engine)
  and [environment queries](https://dev.epicgames.com/documentation/en-us/unreal-engine/environment-query-system-quick-start-in-unreal-engine)
  are useful precedents for separating what an actor is doing from where it
  can do it. Use explicit states with a small scored set of reachable combat
  positions, not a bigger state machine to disguise bad movement.
- **Challenge the approach.** [Recast/Detour](https://github.com/recastnavigation/recastnavigation)
  is a real future candidate for tiled, generated worlds; routing and executing
  the route are different jobs. Birch's current
  [grounded actor sweep](https://github.com/neotions/birch/blob/babd47fbc904fa53197465fe93312a3f7bd82086/engine/src/world_play.cpp#L1198-L1255)
  requires a continuous support plane. A full navmesh will not make the
  existing motor climb. Start with an authored graph of movement-compatible
  positions in this dungeon. If slicing actors into legal lanes leaves
  dead spots in real play, scope a generic step-aware traversal API separately.
  A recent [AIIDE guard study](https://arxiv.org/abs/2508.18527) explores
  composite potential fields for patrol and pursuit, not a validated fix for
  a Birch actor with no collision-valid route.
- **Revise for combat feel.** Valve's [Left 4 Dead pacing talk](https://cdn.fastly.steamstatic.com/apps/valve/2009/GDC2009_ReplayableCooperativeGameDesign_Left4Dead.pdf#page=48)
  distinguishes building pressure from leaving room to recover. Apply that
  to disclosed room beats, attack spacing and re-entry. Do not use runtime
  LLMs, random spikes, or hidden health inflation to rescue the authored
  campaign. The portal can later vary pressure on a known layout before
  trying generated geometry.

### What runs in game code

Perception produces a recent sight or hit observation, not perfect knowledge.
States: patrol/idle, investigate a last-known position, pursue/reposition, wind
up, commit, recover, return. Revalidate path segments with the actual actor
body. If no path exists, move to a reachable guarding point or search and
return. Don't stare indefinitely, teleport, or rotate to track after the
attack commits. Limit costly queries by active room and refresh on meaningful
changes; movement, telegraph commit and damage are still fixed-tick. Start
with one hard melee attack slot in solo, reserved through the strike and
released on interruption, return or death; ranged and zone pressure also need
a cap that preserves a safe answer. Tune in play, not from counts alone.

The five families have different tells and answers: Night Shade's moving ring
means change spacing; Lantern Shade's eye flash and planted cast mean break
sight or sidestep the actual visible bolt; Giant's braced sweep means get out
of the angle and punish recovery; the low silhouette and advancing gravel of
a burrower mean cross its committed line; the rooted spore creature's swelling
veil means abandon a patch of floor, then punish while it vents. Ranged has
usable sightlines, melee has cover and a route into reach, and magic can
reposition via the same public mechanics. No class-specific progression gates.

Cavern owns geometry, actor definitions, positioning rules, cue style, encounter
order, loot, puzzle and resets. Birch retains collision, entity lifetimes,
fixed ticks, actions, effects, animation, mounts and instance transitions.
No changes to Dangerous Realm or its shared policy to patch one Cavern room.

## Acceptance: do not ship on spawn tests

- Graybox the route at player height, then verify collision in the actual packed
  world. Walk both sides of each loop and the natural zipline deck, solve the
  puzzle with the game input, and prove the top-to-entry shortcut cannot skip
  the four-key gate.
- In a native build, start the Giant outside melee distance from the actual
  arrival. Observe displacement around an occluder, a visible wind-up,
  one hit on a stationary player, a miss on a dodge, recovery, and retreat.
  Verify no wall hits, no damage from an unreachable shelf, and no indefinite
  aim-only state after losing sight. Repeat movement validation for each role
  and trace state, target, path outcome, attack phase and damage.
- Play the whole entrance-to-door route with normal gear, at least once each
  as melee, ranged and magic. Record time by room, hits taken, pressure
  decisions, where the route was unclear, and first-run versus learned-run time.
  No arbitrary minimum duration, no increased HP for its own sake. A player
  should not solve every room by backpedaling and holding one button.
- Prove all four rewards and keys, safe retreat/re-entry, and an empty fifth
  room. Profile the real route against the GPU residency limit and verify
  narrow room loading does not stop collision. A native capture is evidence
  of what happened in that run only; no editorial banners or tooltips.
