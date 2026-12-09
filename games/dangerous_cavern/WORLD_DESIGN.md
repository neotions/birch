# Birch Brook: first-world design

*Dangerous Cavern 0.01 on Birch 0.5.8.* This is the design target and its acceptance sheet, not a playtest sign-off. The [game README](README.md) covers building and running it. [world.cpp](world.cpp) owns the geography.

## Current direction: a valley with relief and a cave to discover

John's first walk identified two problems the mechanical tests missed: the valley floor felt flat, and the forest road delivered him to an obvious hole in a hill. Keep Birch Brook and the surrounding range. Change the shape of the ground, the destination of the public road, and what a walker can see. The figures here are design coordinates, not test results.

| Place | What to build | How it should feel on foot |
| --- | --- | --- |
| Birch Brook | Keep level pads for the green, working doors and the mill. Let the bank drop to water and the orchard rise behind the houses. Use low retaining stone, a path that contours around a bank, or roots exposed on its cut where the slope makes those details plausible. | From the mill, you look *up* to a garden or roof; from the first terrace, you look *down* at the crossing. That change should be apparent before reaching the woods. |
| Meadow and woods | Orchard/meadow ribs near `(1270,1030)` and `(1520,1040)` frame a shallow seasonal drainage. The main trail crosses it near `(1543,1187)`. Ferns and cobbles collect in the damp channel; pockets of light and hardwood crowns belong on the shoulders. | The walk alternates across and along a slope. You can tell which way water would run. A flat strip with random rocks on it does not pass. |
| Public ridge trail | Climb past `(1618,1305)` and `(1686,1441)`. Around `(1746,1488)`, the obvious tread carries on toward the overlook. | Someone who never finds the cave still enjoys a complete walk and a view back into the basin. The road does not exist solely to point at the cave. |
| Mountain cleft | Set the threshold into an existing wooded flank near `(1868,237,1558)` (x, floor y, z), opening west. An erratic near `(1843,1548)` interrupts the straight view; the approach slips around its uphill side. Nearby hemlock, mossy rock and discontinuous gravel should frame an undercut, not a formal arch or a large cleared plaza. | Feet at the threshold are about **41 m above the green**, versus 15 m in the first design. Discover the dark gap at walking scale. From inside, the narrow opening frames woods and sky rather than the entire approach road. |

```mermaid
flowchart LR
    T["Birch Brook and mill"] --> B["Orchard bank"]
    B --> G["Seasonal gully crossing"]
    G --> F["Mountain shoulder"]
    F --> O["Public path: overlook"]
    F -. "less distinct side tread" .-> E["Erratic; turn around the rock"]
    E --> C["Wooded cleft"]
```

**Information is terrain, too.** The public trail may have a sign and a map line to the overlook. Do not name the cavern on that sign, drop a cave map pin, or draw the hidden approach as a continuation of the public road. Discovery should come from a physical clue (for example, a sliver of darker rock from one angle), not a tooltip. No quests, portals or changes to combat are needed.

**New acceptance gates.** Compare eye-level views at the mill bank and orchard; there must be a legible, usable height difference, not just a higher maximum somewhere else in the map. From the public junction, the mouth should be occluded by solid terrain, even without leaves. Walk the public route without entering the cave, then the side route under the ledge without jumping or teleporting. Look back from the upper walk: town and valley should read as lower ground. These are follow-on checks; none is proven by the first-pass results below.

---

## Archived first design and evidence (0.01, pack revision 3)

**Make a place worth coming home to before asking anyone to save it.** From the green you should be able to choose between crossing the brook, wandering into somebody's garden lane, and walking uphill to see the valley. That choice matters more than the number of buildings. The cave is a discovery at the other end of a familiar walk, not a dungeon door across a lobby.

## Read it on foot

```mermaid
flowchart BT
    G["Birch Brook green · spawn"] --> M["Mill bridge · wide plank crossing"]
    G --> W["Workshop and garden lane"]
    W --> F["Side footbridge · narrow crossing"]
    F --> N["North-bank cottages"]
    M --> N
    G --> O["West ridge path · optional overlook"]
    N --> E["Meadow edge · last look back"]
    E --> H["Northern hardwoods · canopy gap"]
    H --> R["Cool drainage · hemlock and spring"]
    R --> S["Granite shoulder · trail turns"]
    S --> C["Cave mouth · daylight behind you"]
```

This is a map of connections, not quest order. The loop belongs to the villagers: carts can use the wide bridge to the mill; someone leaving the workshop can go home by the smaller crossing. Keep the through lane open, the well **beside** it, and house entrances facing a route someone would use. Timber framing should break up pale plaster walls. Roof heights, door placement and the creek-facing wheel should distinguish the mill from a cottage without a label. The tone is the comfort of a starter town, not a copy of one.

### About 300 metres, not 300 metres of the same trees

Positions are world cells `(x,z)`; one cell is a third of a metre. Walking distances below are rounded geometric distances along the authored three-dimensional trail, not elapsed time or GPS from a gameplay recording.

| From green | Anchor | What changes for the walker |
| ---: | --- | --- |
| 0 m | (1400,850) | Start at human scale. Doorways and the open bank give the player somewhere to go without an instruction. |
| 25 m | (1400,925) | Look sideways from the bridge: moving water below, another crossing downstream. The wheel and water explain why the town is here. |
| 57–120 m | (1414,1020) to (1530,1170) | The last mown ground gives way to a gap in the hardwoods. Leave room to turn and see the roofs disappear rather than cutting directly to dark forest. |
| 154–191 m | (1535,1270) to (1496,1375) | Cooler hemlock cover, fern patches, downed wood and a localized spring. The attraction here is a sound or a movement *off* the path. |
| 224–275 m | (1520,1470) to (1568,1610) | The path begins to follow stone rather than water. Frame the shoulder with trees; do not plant a tree in the reveal. |
| 293–306 m | (1600,1650) to (1588,1690) | Round the last bend; rock above and to either side makes the hollow legible. Walk under it without jumping. Turn back: the same daylight is still there. |

The two ends are about 287 m apart horizontally. The walk gains 15 m net elevation. These are checks on the authored route; player clearance and skyline are **separate** checks.

### Woods with a reason

Use the local landscape as a reference for *relationships*, not an inventory. The [US Forest Service's Bartlett Experimental Forest](https://research.fs.usda.gov/nrs/forestsandranges/locations/bartlett) describes beech, sugar maple, yellow birch and hemlock on rocky, glacial soils. Put mixed broad crowns at the light gap and dark, tapered crowns in the drainage; a stand should be recognizable from across the trail. Break up the understory rather than placing the same fern at uniform density.

[Fieldwork at Hubbard Brook](https://hubbardbrook.org/the-hidden-dynamics-of-hubbard-brooks-headwater-streams/) describes headwater flow that can disappear into leaf litter. The little wet pocket in the woods need not be another permanent river. Keep the louder brook near town and leave quiet stretches on the trail. Let a hare cross a patch of daylight or a jay lift from cover; leave room for a player to stop and watch. Trees, herbs and wildlife have game-world identity, not just colored faces in the renderer.

### Beyond the last playable step

The authored terrain is 2,880 × 2,880 cells (960 × 960 m), 49.4% of Mountain Vista's horizontal area. The playable valley is **smaller than the pack**: the player stops inside the surrounding ridges. Give each bearing an identifiable silhouette, including an uneven saddle visible from the trail. Use broad, coherent slopes in the outer belt; spend fine voxel variation and entity density where a player can walk up to it. Don't confuse compressible with flat, or distant with a painted sky. Check the actual pack size and rendered horizon separately.

## What stays out of this pass

The existing wand, sword, bow and potions keep their Dangerous Realm feel and tuning; the starting wand remains purple. A Night Shade belongs inside the cave, not in the green. Do not seed the road with tutorial popups, quest markers or chests. Later, the portal beneath the cave threatens Birch Brook; quests recover items for its door, ending in a boss fight. Later wand progression runs common, uncommon, rare, epic, legendary. None of that is needed to make today's walk interesting. The standalone game owns these decisions. Birch owns streaming, entity identity, combat and rendering.

## Acceptance: what a count cannot prove

1. At normal player eye height with directions hidden, can you find a crossing, recognize the mill, and complete the two-bridge loop without walking through a wall? Check an actual doorway too.
2. Walk from the green to the cave in one session. No debug teleport for this check. Cross the rock lip, look back to daylight, and return. No loading transition, head collision, or mandatory jump.
3. Take unlabelled stills of the green, hardwood gap, wet woods, and mouth. If the woods look alike despite different species counters, change the silhouettes and sightlines, not the labels.
4. Inspect a plant and watch one animal without approaching it. Walk from a creek source into the quiet woods. Presence in a registry or a source list does not prove any of these perceptions.
5. Stand at the west lookout and check the **player-facing** horizon; sample outward at each playable margin too. No trench rims, blank drop-offs or last-row cliffs. A summit height from a map query is not this test.
6. Check the canonical Windows game and its packed world, not only the procedural source. Report the difference between geometry verification, rendered stills and a live walk; none substitutes for the others.


### Windows verification for 0.01

On pack revision `3` (51,403,893 bytes, SHA-256 `891c6db3fa2f7282a2822bcb4cf872085a7c4a63028bd2c355fefb7809b4a858`), the final Windows selection recorded 22 passing tests. The character-motor cases walk from spawn to the gear table, pick up the wand, follow the packed trail to the cave and its Night Shade, and separately climb to the ridge without teleporting. The horizon check samples sixteen bearings from the green; it is not a survey from every boundary position. Native eye-level captures separately confirm framed house walls, a wooded approach, an open cave mouth and the valley view. The coarse/detail join is still visible on the near slope at the lookout. No claim here of a player-completed return trip, a full map-edge inspection, or an audio listening test.
