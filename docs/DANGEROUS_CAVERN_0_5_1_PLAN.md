# Dangerous Cavern 0.5.1 · From Ice to Sea

**Local Windows playtest · 15 December 2026**

Companion to [Birch 0.7.1](BIRCH_NEXT_ENVIRONMENT_PLAN.md) and the [0.5.0 Strange Dimension foundation](DANGEROUS_CAVERN_0_5_0_PLAN.md). The design below is the review brief. The [build notes](#windows-playtest) separate implemented changes from work still awaiting playtesting.

## The update in player terms

> From the Bell of Winter you can watch a squall swallow Gullrock Light. The rain sweeps across the marsh and hides the mill wheel below you. Up here, the first flakes start to fall.
>
> Three settlements share this valley. Birch Brook lives by the river, Rogue’s Den keeps its own rules in the woods, and Snowcap tends a mountain pass that nobody can cross anymore. Follow the water downhill and you’ll find the ocean. Follow it uphill and you might find where night gets in.
>
> At the Upfall, anyone carrying Strange Matter can make the jump. Your friend can stay behind. When you get home, compare how long you were gone.

## A new map built around one river

Start with an empty heightfield. Draw the watershed, coastline and impassable ridge lines first. Build new routes around them. Reuse the Hearth, mill, trades, bridge pieces, vegetation, lighthouse, cabin and ring assets. The [Brook 15 prototype](DANGEROUS_CAVERN_0_5_0_PLAN.md#birch-brook-overworld-overhaul) supplies components and regression cases. Its footprint, waypoint lists and old camera positions can change.

![Proposed valley routes from Gullrock Light through Birch Brook to the forest and glacial pass](images/dc-0-5-1-valley.svg)

*Internal route study. The dotted spur and future cave label stay off the player map. The drawing establishes connections. Set distances by walking the terrain.*

Meltwater leaves the frozen lake above Snowcap, drops through a narrow gorge, opens into the mill basin and spreads across a tidal marsh. The ocean is the only open horizon. The player should be able to guess why people settled here, how they get supplies and why they stayed.

### The first walk

1. **Birch Hearth to the landing.** Keep the familiar starting room, class supplies and original return point. Frame the first enormous ice face between two warm roofs. A turn down a narrow lane reveals the mill drop by sound before sight. Keep Pixel, the rod, timber shed, Mara’s hearth and trading counter within a short working circuit. Put gardens and stacked winter fuel on the high side of the flood line.
2. **Downstream to Gullrock.** Follow a cart track through grazed fields and broken stone walls. Cart ruts vanish beneath the water at the Drowned Orchard. A raised plank walk takes over. Reeds give way to bare granite and the full sound of the surf. The striped tower disappears behind the headland once before the climb to its door. The keeper’s porch is shelter for one household. Gullrock remains an outpost.
3. **Upstream to the fork.** Cross the mill bridge into an open riverside meadow. Let the road narrow under a canopy, then open at a recognizable split. A worn log chute climbs left over a wooded hill. On the right, the public road crosses rushing water toward the snowy pass. From the split, see the pass and hear the crossing. Keep both the ring and the cave mouth out of sight.
4. **Left to Rogue’s Den.** A deep stand of hemlocks muffles the river. Hear the crowd or the tavern fire before the hill falls away into a former timber yard. Recess the PvP ring into that yard. Fit the tavern into the bank, with spectator benches, canvas roofs and a path around the chalk. Take the Broken Flume back to Old Cut and return by the forester’s route.
5. **Right to Snowcap.** Follow the public overlook road through mixed woods, spruce, exposed granite and wind-packed snow. A narrow stream disappears behind a fold in the rock near Knockwater’s current location. Leave that turn unmarked. Above it, sheltered log cabins face a communal hearth. Lean wooden skis under the eaves, keep a downhill clearing and leave a buildable shelf for later. Walk beyond the last porch to the Bell of Winter.

### Three landmarks with a reason to stop

| Place | What happened here | What players can do |
| --- | --- | --- |
| Drowned Orchard | A shifted channel left apple trees and a cider press standing in brackish water. One tree still bears fruit. | Follow the submerged wall to a dry fishing bend. Pick up the high route home when the marsh fills with mist. |
| Broken Flume | A timber chute once fed the mill from the logging camp. A washed-out span left its supports standing over the gorge. | Follow the surviving trestles to a footpath under the break. It connects the Den to Old Cut without forcing a jump or a PvP crossing. |
| Bell of Winter | The warning bell outlasted the pass. Glacier ice covers the road beyond the pillars. | Look down the whole watershed. In still weather, a single unexplained toll can carry back to Snowcap. Leave its cause open. |

Give Nell’s [High Water](../games/dangerous_cavern/README.md#high-water) story physical evidence. Match a stain on the mill sill to fresh boards on the bridge and driftwood caught above the marsh. Keep the Wood Troll, forester’s strongbox, axe marks, flooded prospect, waterfall spring and manifest in their quest order. The return route must also work for someone who never took the quest.

### Where the world ends

- **North and east** use glacial headwalls, deep clefts and overlapping ridges. Let a walker reach the bell and the frozen lake safely. The sealed ice face beyond the lake reserves a second dungeon site. No open exit, quest gate or loading prompt belongs there yet.
- **South** uses steep wooded spurs that overlap as they drop into sea cliffs. Keep real rock behind gaps between trees, including when foliage detail falls away.
- **West** keeps swimmable coves and low exit banks inside a ring of rocky points and offshore reefs. Break up escape lines at swimmer height with actual terrain. From the tower and the bell, continue open water to the horizon and carry distant ridges beyond the collision area. Clear weather must hold up without a fog curtain.

Begin inside the current 960 m square terrain. Its playable interior is about 533 × 640 m. Measure the longest walk, skyline and stream cost before moving the playable limits. Preserve the roughly 300 m outing from town to Knockwater as a first pacing reference. Test sightlines after each terrain pass from the road as well as the peaks.

## One Strange Dimension, three local wounds

The place on the far side has begun taking pieces of the valley. A familiar object appears there while its original still stands at home. Each portal borrows its region’s shapes, sounds and movement. Keep the deep cave darkness, violet stone, particles, inverted growth and hanging water recognizable across all three.

| Settlement | Way in | What the far side has taken | Scope |
| --- | --- | --- | --- |
| Birch Brook | Knockwater Cave → the Upfall | The mill’s uneven paddle rhythm comes from the lake overhead. An ochre leaf moves against the current. | **0.5.1** opens the existing crossing to eligible campaign players. |
| Snowcap | A future second cave under the glacier | An upside-down cabin hangs in blue ice. The same pair of skis rests beside the same door back home. | **0.5.1** reserves the approach and sealed site. The second cave and crossing follow later. |
| Rogue’s Den | A future entrance tied to the timber works | A broken flume runs through hollow trees, carrying splinters uphill. A cheer echoes from an empty clearing. | **Future** portal. Keep the approach independent of PvP. |

Keep the [lore thread](../games/dangerous_cavern/LORE_THREAD.md) quiet on the first visit. The rail remains optional. Let returning players recognize the missing pieces before anyone explains them. No timed destruction of the towns or progression loss.

### Crossing and coming home

Follow the [0.5.1 travel rules](DANGEROUS_CAVERN_0_5_0_PLAN.md#051-crossing-and-return).

- In solo and multiplayer, check each jumper’s Strange Matter ownership. The Bag travel cooldown does not block an on-foot jump. A companion without the item stays on the bank. Preserve the separate Dungeon Test start and keep test equipment out of campaign saves.
- Reuse the fixed landing, seeded passages and shuffled chambers. The host owns the active trip, its origin, seed and content revision. Joining players see the same route. Carry the origin through the return path so a future Snowcap trip cannot deposit someone at Knockwater by mistake.
- Offer a free walk back to the bank and the normal out-of-combat Orb of Returning. Record the first discovery once. A wipe restores the last safe checkpoint. Rejoin the active trip after a disconnect. If the trip no longer exists after a restart, recover at its safe origin bank.
- Test two expeditions before choosing repeat rewards or the reset trigger. Keep the hunt bell independent of expedition lifetime.

### The ring

Walking inside the white circle opts a player into PvP. Keep clear spectator routes from every entrance. The host checks the attacker at release and both players at impact for direct sword, arrow and wand attacks. A shot fired from the benches stays harmless to players. Class equipment keeps its existing enemy targets. Normal health and respawn rules apply. Solo players can walk the entire camp.

## Build order and review points

| Pass | Review before expanding |
| --- | --- |
| 1 · Bare valley | Walk both directions from the Hearth to each destination using the ordinary motor. Check the fork, stream, hidden turn, climb and coast before detailing buildings. Record where a first-time walker gets lost. |
| 2 · Gullrock quality | Review [the Birch comparison route](BIRCH_NEXT_ENVIRONMENT_PLAN.md#comparison-walk). Match the clear-day view first, then follow one squall from sea level to snow. Protect cave darkness. |
| 3 · Settlements and routes | Play the fishing, woodcutting, cooking and trade circuit. Finish High Water. Reach the Den and return by the flume. Walk past the hidden turn to Snowcap, then find the cave on a second pass. Check signs, residents, collision, minimap and audio after moving each site. |
| 4 · Living world | Watch dusk from the mill, walk the woods during the night encounters and follow the lamps home. Test the three landmarks in fair weather and low visibility. Look for dead ends, floating foliage and terrain seams. |
| 5 · Campaign and release | Complete Brook → Knockwater → Strange Dimension → Knockwater → Brook in solo, two-player and five-player play. Leave someone in town. Exercise a late join, wipe, reconnect, failed transfer and host restart. Run live ring duels and negative boundary checks. |

**Save and pack safety.** Test copies of older solo and account profiles. Check saved player positions and both ends of cave travel against the new terrain. Use a safe local landing when possible and the original Hearth spawn when necessary. Preserve inventory, XP, skills, quest flags, rewards and both travel timers. Never restore someone into active PvP. Match the client and host terrain revision, reject incompatible peers and verify the packaged game after extraction.

**Evidence for sign-off.** Keep an uninterrupted player-height walk alongside stills, automation, frame traces and live multiplayer notes. Record the exact build and packs used. A successful destination preview covers only that viewpoint. The first review is the bare valley walk.

## Windows playtest

The local 0.5.1 client and host use Birch 0.7.1, Brook 16 and Knockwater 6. Update both ends together. A 0.5.0 host cannot serve this client. The Windows playtest archive contains the client only.

- **Overworld.** The Hearth and the mill are familiar. The new drainage and relief connect the marsh boardwalk, headland, wooded hill and glacial pass. Follow the Broken Flume between the Den and Old Cut to avoid the ring. The shoals, rock faces and upper ice close the playable routes. The map leaves the hidden Knockwater turn unmarked.
- **Strange Dimension.** The host chooses a shared route for its session. Only a completed jump sets the discovery flag. Walk back through the light or use the Orb outside combat. The landing borrows the waterwheel sound and an ochre leaf. Snowcap's second cave, the Den crossing, biome variants and repeat rewards are future work.
- **Saves.** The server validates a saved cave return against the current terrain. A blocked return falls back to the Hearth before the character transfers. Loading a pose inside the arena places the returning player on the spectator approach. An interrupted expedition can resume during the same host session. A cold start recovers at the bank.

### Verification scope

The main Windows run passed 190 DC tests. A focused follow-up passed all four Brook weather cases including the new bell envelope. The separate campaign run passed 58 tests. Coverage includes a real two-socket Knockwater fight, reconnect, death and respawn, a blocked old return point, a jump while Strange Matter recharges, both return methods, a peer left in town and admission of five players with refusal of a sixth. The account-pipe restart case needs its separate fixture. The Go accounts and reports suites passed. The fixture's native profile and cave returns passed, with the final drain and restart result unconfirmed.

With the final shoreline, 11 targeted terrain and weather tests passed. The motor walked the five valley branches and the additional spur through the lightkeeper's porch and front door in both directions. Four network tests were repeated on the final packs, including the old cave rescue, the party cap, both ways back from the dimension and the two-socket Knockwater run. All four passed.

**Extracted build.** `Dangerous-Cavern-0.5.1-windows-x64-from-ice-to-sea.zip` has SHA-256 `b7d205d5c856c9126c2ccb7997871bb6bb84c9e5522af758fbe16bb261c86532`. The extracted client, accounts helper and both packs matched the build byte for byte. The title and six offscreen previews loaded successfully. They covered Gullrock in clear and storm conditions, the Bell, snowy cabins, Dungeon Test at the Upfall and Strange Dimension. An earlier staging run exited abnormally on a Bell preview in a temporary directory. Subsequent extracted runs passed, including a repeat launched from an unrelated working directory. The original cause is unconfirmed.

Still open for release review are a complete live five-player expedition, human duels and spectating, visual review of the entire perimeter, a first-time player's walk without route hints and the [performance comparison](BIRCH_NEXT_ENVIRONMENT_PLAN.md#local-measurements).
