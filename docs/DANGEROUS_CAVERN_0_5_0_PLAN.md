# Dangerous Cavern 0.5 | Strange Dimension

**Planning draft · 14 December 2026**

**Decided.** Keep [Dungeon Test and the first portal behavior](DANGEROUS_CAVERN_0_4_9.md) in **0.4.9**. In Dungeon Test anyone can jump into **Strange Dimension**. In normal solo and multiplayer, the jump takes neotions there. Everyone else sees credits and returns to the original Birch Brook spawn. Build out the realm in **0.5.0** and open it to players in **0.5.1**. The scene designs and playtest checks below are proposals.

> You spend an afternoon getting to the other end of a railing. Your friend, who stayed on the first step, saw your hand move an inch.

The [lore thread](../games/dangerous_cavern/LORE_THREAD.md) gives us a reason to change the route every expedition while letting players get to know the places along it. The [existing iron rail](../games/dangerous_cavern/trail_visual.hpp) already shows a tiny inverted forest moving between the two marks. In 0.5.0 we build the walk that fits in that space.

| Milestone | What players can do | What the team needs to prove |
| --- | --- | --- |
| **0.4.9 · Portal preview** | Choose test weapons and spawn at the entrance or portal. Jump through in any mode. | Check the private preview and credits routes separately. Nobody else in the party travels. |
| **0.5.0 · Build the realm** | Use the test start at the Upfall to iterate on the landscape. | Explore the shore, city and way back. Check terrain, atmosphere, navigation and character isolation. |
| **0.5.1 · Open the Upfall** | Cross from Knockwater with an existing character, explore together, bring something home and return on another visit. | A full campaign trip survives defeat, disconnect, a host restart and an older save. Other players can keep playing in Brook and Knockwater. |

## The world comes first

Knockwater happens to touch Strange Dimension at the Upfall. A Night Shade walking its own path can arrive in the cave by accident. Now the player gets to make that turn too.

**Build recognizable places first.** Make one continuous, hand-built route for the menu test. Later, generate the connections between places. The same stair could bring you to a city street on one trip and a roof above that street on another. Someone who remembers the city knows where the stair inside the tower leads.

| What persists in the design | What can change on the next expedition |
| --- | --- |
| The shore visible through the Upfall, with a way back to Knockwater | Where the iron stair takes you when you round the first bend |
| The city's frozen lightning, tower, streets and elevated walks | Which side of the city you enter, what you can see first and where you find the way out |
| The hum in the iron, five violet lights, a gold leaf | The angle from which you witness a familiar event, or whether you encounter it at all |
| Places worth recognizing many visits later | The distance between them, their order and the paths creatures take through them |

This lets Birch Brook stay the ordinary place you come home to. Give the far shore a way to get your bearings and regroup. Leave the shops, work and hearth in town.

## The first playable walk

In 0.4.9, the far shore is quiet. Light drifts over violet rock and blue water. A few pink birches grow upside down above the ferns. Walk into the light behind the landing to return to the Upfall bank. The city, railing and lightning belong to the proposed expansion below.

### 1. Stand inside the glimpse

The [Upfall vista](../games/dangerous_cavern/knockwater_visual.hpp) shows a path cut through opposite cliffs. Silver fish jump into a lake overhead. The stone behind it is solid. The first few steps on the far side should let a player recognize that exact view from a new angle.

Let a fish break the surface above you. Watch its shadow cross the path. Turn around and see the small, ordinary bank in Knockwater where you were standing. Give the player time to look. Keep the name out of the first encounter, as in *Between Two Flecks*. Let the journal name **Strange Dimension** after the first return.

### 2. Learn a direction

An iron rail goes down a flight of steps. At the bend the hum stops. A Night Shade takes one step past a post and disappears sideways. Walk straight on and the steps lead down to the water. Turn after the Shade and the next tread is a rain-dark city street.

Make the turn discoverable without sound. A loose strip of paper blows around the post and hangs in the rain on the other side. Keep the turn open so a second player can catch up, or the first can walk back and show them. The sound tells you where to look. There is no timing window.

### 3. Cross a city before the thunder

Lightning hangs above the roofs. A tile has lifted off a parapet. Rain is suspended in the air. The player, their party and the things that followed them through the bend can move. Keep normal movement and combat timing. Start with local scenery caught in the instant of the flash.

The party needs to reach the far end of the iron. The street offers cover under stone arches, but a Skipper can meet you around a blind corner. The roof gives you a clear view of the exit and leaves you exposed to a Shade. A tower stair connects both routes. Let players split, see each other across the square and meet again. Use familiar enemies here while we test whether the new geography changes how people fight.

### 4. See what your friend saw

From the street, between the uprights, a great black hart leans over the rail. From the walk above, a Night Shade tilts its head. One gold leaf shakes loose. The five violet lights keep turning through the change of viewpoint.

Give a solo player both sightlines by walking a few steps. Two players can disagree about the animal and agree on the instant the leaf fell. Put this encounter across a gap, out of combat. One entity owns the motion, lights and leaf. The view determines the silhouette. Leave the question of what lives inside the Hart unanswered.

### 5. Finish the inch

The iron runs out into darkness. Something enormous walks below the stars. Follow the rail to its other rust mark and step back onto the first landing. The thunder finally arrives. From the landing a companion could watch a handprint move the width of a finger across the iron. In solo, your own print is still there when you get back.

The [wheelhouse voice](../games/dangerous_cavern/cavern_camera.hpp) already asks how long you have been gone. Let that line do the work. Nobody needs to wait behind, and the clock in Birch Brook keeps running.

**Save one discovery for much later.** On an early trip, four stars move along a crooked line. Three wait for the fourth. Many expeditions later the player reaches a high plain and sees three great animals waiting for a calf. When it catches up, the stars move. Prototype the distant sight now and keep the plain for another expedition. This is a reason to remember a place across visits.

## 0.5.0 build order

**Start with the first bend.** Build a shore, a stair, a post and a short street. Walking straight leads down to the water. Turning takes you into the city. If a newcomer needs an objective marker to understand the turn, adjust the sightlines before making a larger map.

| Order | Work | Evidence to move on |
| --- | --- | --- |
| 1. Test entry | Reuse the [Dungeon Test profile isolation](../games/dangerous_cavern/title_menu.hpp) and Upfall start. | Reach the bank without a Hart victory. Entry to the preview respects the same access rules as 0.4.9. |
| 2. Walkable terrain | Give the realm its own world definition, bounds and safe spawn. Build the shore, two levels of the city, the short walk under the stars and the returning stair. | Start on solid ground. Walk the full route both ways using ordinary movement. Check stairs, headroom, drop recovery and visible landmarks. |
| 3. Atmosphere | Compose the hanging lake, iron rail, frozen lightning and four stars. Keep both viewpoints at the railing accessible. | From the shore, identify the next destination. From the city, find the way back unaided. Check the view at normal settings and with optional effects off. |
| 4. Isolation | Start fresh every test visit. Keep the regular Play, Dungeon Test, Multiplayer and Fabric paths intact. | Enter twice. Verify existing characters retain location, items, XP, rail flags, travel timers and hunt progress. Check that regular players still see credits and return home. |

## After the world test

The following ideas inform the layout. They are outside 0.5.0. Try the same place from two directions before committing to an expedition generator, combat or a multiplayer format.

### Two expeditions to compare

| Trip | From the first bend | Choice in the city | What to watch for |
| --- | --- | --- | --- |
| A | Come out beneath the arcade. The iron continues on a roof across the square. | Cross the exposed square to the near stair or circle under cover to the tower. | Does the player discover the high walk and look back at the animal below? |
| B | Step onto the tower roof. The iron now continues into a low arch beyond the street. | Descend inside the tower or cross the roofs and drop behind the Skipper. | Does knowing the tower help? Does the player pick a different fight or approach? |

Give a new tester A then B without explaining the change. Ask them to lead a friend back to the square. If they can name the same landmark and explain why they took a different route, the design is working. If both trips play the same, change the connections before adding more places.

### Changes needed before shared expeditions

- **Area identity.** The [wire format](../games/dangerous_cavern/campaign_protocol.hpp), [host](../games/dangerous_cavern/campaign_host.cpp) and [client mount](../games/dangerous_cavern/campaign_presentation.cpp) now distinguish the three areas. Extend this to distinguish multiple trips in the same area. Reject unknown areas and mismatched revisions. Check split-party loading, respawn and the 4,096-byte snapshot limit.
- **Movement and presentation.** Start with one packed map of authored places. Change which exits connect, leaving the terrain of each place intact. DC owns the connections, encounter state and destination rules. [Birch](ARCHITECTURE.md) owns collision, movement and entity lifetime. Commit a turn only once the destination has safe footing. If it fails, keep the player on the original step. The host or solo simulation sets the leaf fall tick. [CavernPresentation](../games/dangerous_cavern/cavern_presentation.hpp) draws the leaf and lights from that shared event.
- **Expedition lifetime.** [LastPlace](../games/dangerous_cavern/last_place.hpp) currently validates two areas. The host or solo session selects a route using a seed and content revision. A wipe or reconnect should preserve the route. Reject input from earlier trips. Exercise one, two and five players, including a split party and a late arrival.

## 0.5.1 crossing and return

1. **At the Upfall.** Extend the existing jump at the water to each owner of [Strange Matter](../games/dangerous_cavern/knockwater_state.hpp). Keep the [rail story](../games/dangerous_cavern/between_flecks.hpp) optional. The [Bag action](../games/dangerous_cavern/orb_travel.hpp) still gets you to the bank on its own 20-minute timer. Crossing on foot checks ownership even when that timer is running. A friend without the item stays behind and can continue the hunt.
2. **During the trip.** Anyone joining the active expedition gets its existing route. Keep party progress independent of the Knockwater hunt bell. On a wipe restore the last safe checkpoint. On a dropped connection restore the same trip if it still exists. After a restart without that trip, recover on the Upfall bank with the route home usable. Validate older solo and [account profiles](../services/dcaccounts/profiles.go) on copies.
3. **Coming home.** Offer a walk back to the Upfall without an item charge. Keep the Orb of Returning available under normal out-of-combat rules. Carry a first discovery home in the journal. Decide the repeat reward and when players can start a new expedition after the two-route playtest. Prevent duplicate grants on reconnect or replay.
4. **Before release.** Run Brook, Knockwater, Strange Dimension, Knockwater and Brook on matched extracted builds, solo and with friends. Repeat after a hunt reset, with a returning owner, and with a player still in town. Verify both travel timers, previous XP, equipment, first-clear credit, failed transfers and safe recovery. Record live play separately from automated checks.

## Starting evidence

The [0.4.9 Windows candidate](RELEASE_0_7_0.md) is the baseline. Its [playtest checklist](DANGEROUS_CAVERN_0_4_9.md) remains open. On 14 December the existing Windows Release binaries passed seven focused gameplay cases covering XP, the Hart, rail, five landings, replay and return, plus the personal Strange Matter grant and an absent-host check. The co-op trip and two connection checks failed during setup or admission. A separate local socket check returned access denied. Repeat on a machine with working loopback before drawing conclusions about co-op travel. Those baseline results predate the implementation. See [the preview checks](DANGEROUS_CAVERN_0_4_9.md#local-verification-on-december-14) for the subsequent 0.4.9 build.
