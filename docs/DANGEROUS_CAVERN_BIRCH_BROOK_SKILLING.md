# Birch Brook · Two currents, three levels

**Dangerous Cavern 0.4.6 design study · December 12, 2026**

The direction is a full town rewrite around skilling. Keep the forked river, an island with the Birch Hearth, a denser hillside and several ways to play at the same stretch of water. **Woodcutting, Fishing and Cooking are the three playable skills planned for 0.4.6.** Design six buildings into the town now. The blacksmith, apothecary and farm give the other trades a home for a future update. The images are design targets. Dimensions, rewards and API names are proposals for playtesting.

![Concept art showing all six trades from the dock, from the fish drying under the awning up to the farm on the skyline.](images/birch-brook-six-trades.png)

[Original landing study](images/birch-brook-landing.png) · [Six-building concept at full size](images/birch-brook-six-trades.png) · [Route map](images/birch-brook-skilling.svg)

## The walk that sells the town

Leave Mara's inn. At the top of the front steps you see someone carrying a board over the high bridge. Descend towards the sound of splashing. The same inn you just left now forms the ceiling of a little street. Under its arch you glimpse the end of a fishing rod bending over the water. A friend's line suddenly cuts across the pool, scattering silverfin. Pixel leans over the edge.

Look up from the dock. You can see where you started, where your friend landed the fish and where the bridge leads. All three should fit in a normal gameplay view. Build that sightline first.

![Proposed route map with two river channels and three connected elevations](images/birch-brook-skilling.svg)

The map shows connections. Use the dock image for the density, silhouette, materials and light. The numbers are design annotations only.

## Six buildings, three playable skills

Keep the dock view intact. The open shed on the left, the shaded roof above the fishing rod and the warm street beside the inn become places the player can enter. Turn the corner or climb to find the rest. Leave a clear view of the waterfall and the person crossing the upper bridge.

| Map | Building | How it fits the scene | 0.4.6 activity |
|---|---|---|---|
| 1 | **Alden’s timber shed** | Keep the open front and stacks of pale logs on the left. The rear gate leads out towards Old Cut. A saw bench and a splitting block sit under the overhang. | **Woodcutting** from fallen limbs to straight stock and kindling. |
| 2 | **Fishing hut** | Turn around at the quiet landing. The roof above Pixel belongs to a hut on short pilings. Rods hang under the eaves and a hatch opens directly onto the dock. | **Fishing** with a bait basket, ordinary casts and moving shoals. |
| 3 | **Mara’s cookhouse** | A small adjoining building shares the Hearth’s roofline and stair landing. The serving window faces the steps. A covered back stair carries fish and firewood up from the lower street. Keep the stone arch open. | **Cooking** at the hearth and smoking rack. |
| 4 | **Blacksmith’s forge** | Set the forge into the stone yard beside the high bridge. From below, a short chimney and the orange glow under its roof give away its location. | A smith works the bellows and quenches metal. Player smithing waits. |
| 5 | **Apothecary** | A narrow shop above the mill wheel on the uphill walk from Nell. Bunches of drying herbs cast shadows across the windows. Nell keeps the potion counter and High Water. | A resident tends the drying racks. Player brewing waits. |
| 6 | **Wren’s farmhouse** | Climb past the apothecary to a farmhouse with a seed loft and a patch of gold grain visible above the inn. The beds step down the rock in narrow terraces. | Wren works the beds. Player planting and harvesting wait. |

Each building needs a usable entrance, an interior or covered work area and a route that makes sense for deliveries. The three future trades can have resident routines without displaying locked skill buttons or offering XP. Mining is outside this first set. The flooded prospect still serves High Water.

| Street | What happens here | How the streets overlap |
|---|---|---|
| Waterline · 0 m | A sheltered landing, a bait basket, Alden's timber yard and the wheel where the channels meet. A narrow towpath follows the still arm. | Walk beneath the Hearth. The inn's back door opens onto the delivery lane. A short footbridge brings you to the timber yard. |
| Hearth lane · +4 m | Mara's front door, the starting threshold, Nell's shop window on the mill walk, gardens and homes sharing walls. | The inn steps overlook the landing. Take a longer sloping lane with a handcart or the short stairs on foot. Both meet at the same door. |
| High bridge · +10 m | A stone yard, a small hoist, the forge and a row of cottages leading up to Wren’s farm. | Cross above the rapids. The bridge starts near the inn's upper rooms and lands beside the prospect road. The trail to the overlook continues into the woods. |

Keep households close enough that one family's garden wall supports the next family's steps. Vary the rooflines and leave one clear gap towards the woods. The quiet water and the rapids both stay visible from a bridge. Place the actual mill at the drop where the fast arm comes down to the lower pool. Keep water moving downhill.

### What changes over a day

- **Morning.** Alden takes a straight piece from the yard up to the bridge. The first trip demonstrates a route players can follow. Iona opens the sluice and the wheel picks up its familiar uneven beat.
- **Afternoon.** Someone at the upper hoist sends down a stone load. Its shadow passes over a low shortcut. The landing stays open while the smith takes the next delivery up above.
- **Dusk.** Elin lights the bridge. A short run of silverfin moves against the current, visible to anyone looking down. Pixel watches the float. Echo takes the warm step by Mara's door.
- **After dark.** The saw goes quiet, the wheel keeps knocking and one lantern under the arch reflects on the still arm. Let a rare fish leave a wake that travels the wrong way for a moment. Save the explanation for Knockwater.

Keep the direct hike to the concealed cave and the optional Old Cut route. Preserve the Wood Troll, High Water clues, the prospect, the grotto and all chest identities even if their coordinates move. Nobody needs a trade skill level to reach the Hart. Retest the route in both directions, including the new slopes, door clearances, NPC paths, stacked map surfaces and the views that load the densest geometry.

## Start with Fishing

**The minigame takes place in the water.** From the high bridge you should be able to tell when your friend below has hooked something big.

| Attention | Player choice | Proposed payoff |
|---|---|---|
| Idle | Bait a small hanging basket by the inn. It fills once during play and waits until lifted. | One common baitfish. Lift and rebait by hand. No offline stockpile. Keep the existing River creel reward chest distinct. |
| Relaxed | Sit or stand on the quiet landing, cast near a rise, hook on the splash and bring a small fish in through one forgiving run. | Reliable Fishing XP, a catch record and fish you can cook at Mara’s hearth. |
| Active | Walk out to the bend, cast upstream of a moving shoal and guide the float into the seam between fast and slow water. | Choose a species by reading its movement. A clean fight gives a chance at a personal record or a specimen Ned wants to see. |

### One active catch

1. **Place the cast.** Hold primary to set distance and release to cast. Show a small ring at the predicted landing point, borrowing the bow's visual language. The float drifts with the surface. A bad cast can be reeled back immediately.
2. **Read the bite.** Small taps rattle the float. On a committed bite the float goes under, the rod dips and a distinct plunk sounds. Press primary to set the hook. The first fish gives a generous window.
3. **Fight the fish.** Hold to reel when the fish turns broadside. Ease off when the wake straightens and the rod loads up. Step along the bank to pull it out of the current. Releasing too early costs distance. Keeping the rod bent too far for too long lets the fish slip away.
4. **Land it.** Guide it into shallow water. The catch appears in hand and the journal records species, place and best size. Give quick recasting priority over a reward screen. Offer a toggle for sustained reeling and pair every sound cue with movement.

Let common fish forgive mistakes. Give silverfin short fast runs and a deeper fish a slow dive under the bridge. Make a player better at reading the next fish after ten casts. Test fights of roughly 6–12 seconds for common fish and 15–25 for difficult catches. If the ordinary catch becomes tedious, shorten it before adding gear bonuses.

**Five friends, one shoal.** Everyone sees the same rising fish. Each angler gets a personal chance to hook one. A landing can set off a short upstream run that all nearby players can follow. A solo angler can trigger it too. Keep ordinary fishing available throughout the day.

## From the river to the table

Fish supply the meal. Wood changes how it cooks. Cooking gives the other two skills a reason to meet at a warm window above the water.

### Woodcutting · follow the grain

At Old Cut, pick a fallen limb and choose the cut that leaves the longest straight section. At Alden’s block, rotate the end grain, spot the knot and line up a split. The crack follows the grain. A clean split yields a plank for cooking or a length Alden can exchange for a visible fishing float. A rough split still produces kindling. Use fallen wood first so the town keeps its living birches.

### Cooking · read the fire

At the cookhouse, put a fish on the grate. The busy side of the stove sears it, the cooler edge finishes it. Watch the pale band climb up the fish and listen for the change in the sizzle. Flip it once, then slide it off the heat before the edges blacken. Give the cook time to rescue an overdone side. A well-timed meal yields an extra portion to share.

For a quieter option, hang one batch over wood smoke and come back when the chimney gives a soft double puff. It stops when ready. Test an ordinary pan fish for immediate out-of-combat recovery and a smoked portion to carry on the hike. Keep Ned’s one-hour, 15% damage Fisher’s Supper exclusive to Old Knock.

### Together or alone

A friend can drop off fish at the cookhouse while another brings planks. Every ingredient transfer should have a visible owner and a deliberate handoff. Nobody can take another player’s catch, claim their cooking XP or monopolize the hearth. A solo cook can use Mara’s practice ingredients and the communal fire. Supply a basic rod at the hut and a practice log in the yard so each skill stands on its own.

Keep coins in chests, skill XP independent of combat XP and all three skills open to every class. First test permanent personal levels, techniques and records with session-only ingredients and meals.

## What the MMO research changed

| Evidence | Decision for Birch Brook |
|---|---|
| [OSRS Forestry](https://secure.runescape.com/m=news/forestry-the-way-of-the-forester---part-one?oldschool=1) lets eligible trees last for a period after the first cut. [Minnow fishing](https://oldschool.runescape.wiki/w/Money_making_guide/Catching_minnows) rewards watching moving spots. | Let players join the same opportunity. Give attentive players a reason to follow movement. |
| [New World's fishing guide](https://www.newworld.com/en-gb/news/articles/new-world-fishing-guide) describes visible hotspots, casting and releasing line under tension. | A clear wake and a flexing rod carry the fight. Keep the player's eyes on the water. |
| [WoW's gathering update](https://news.blizzard.com/en-gb/article/23892227/updated-25-january-dragonflight-10-0-5-content-update-notes) taught Overload at the first elemental node. Its [Hallowfall derby](https://news.blizzard.com/en-us/article/24130678/the-war-within-content-update-notes) asked for specific catches. | Let the first unusual discovery teach a technique. Give Ned a small list of fish described by habitat. |
| [Guild Wars 2 fishing](https://help.guildwars2.com/hc/en-us/articles/4416447160851-How-Does-Fishing-Work-in-End-of-Dragons) involves tracking a fish. [Five-person skiffs](https://help.guildwars2.com/hc/en-us/articles/4416447108115-How-Do-Skiffs-Work-in-End-of-Dragons) let friends share a spot with personal uses. | Friends can call out a shoal from above without taking away anyone else's chance. |
| [Final Fantasy XIV Ocean Fishing](https://na.finalfantasyxiv.com/lodestone/topics/detail/cd927661a344f9996c8adf16fbb412570d4b7cab) has short spectacular changes in the fishing conditions. | Trigger a shared silverfin run through play. A short visit with friends should still have a chance to see it. |
| [Black Desert's gathering events](https://blackdesert.pearlabyss.com/Asia/en-US/News/Notice/Detail?_boardNo=5733) describe optional mini-games across multiple skills. | Offer a choice between a quick ordinary yield and working a promising log or tending a meal more carefully. |

## API proposal

**Dangerous Cavern owns the skill rules.** Solo and the campaign host call the same C++ rules. The client sends input and displays results. Start with concrete fishing code and extract only the parts a second skill actually shares.

| Proposed DC interface | Responsibility and lifetime |
|---|---|
| `SkillProgress` | Per character. Award skill XP once, resolve thresholds and unlock techniques. Record personal bests. Version solo and Discord saves with empty defaults for older profiles. Preserve fractional combat XP and existing rewards. |
| `SkillSite` | Per world session. Stable site ID, reachable area, current opportunity and personal participation. Keep authored sites separate from transient terrain or prop handles. A shoal can move while players retain their attempts. |
| `FishingAttempt` | Per participating actor. Receive aim, press, release and cancel on fixed ticks. Own the float, bite window, fish movement, line tension and landing. Gate combat inputs while the rod is active. Cancel on stow, death, travel, disconnect or lost water support. |
| `WoodcuttingAttempt` | Per actor and timber piece. Validate the cut, rotate the log and resolve the split once. |
| `CookingAttempt` | Per actor and batch. Reserve ingredients, model heat and doneness, accept a turn or rack selection, and handle collection or cancellation without loss or duplication. |
| `SkillResult` | Authoritative completion. Validate current equipment, site, participant, inventory space and attempt ID. Apply the output and its skill XP together once. A retry cannot double the award. A full bag offers release or space to collect, with no silent loss or repeat XP. |

Use Birch's [held-item controls](../engine/include/birch/world_items.hpp), [world queries](../engine/include/birch/world_play.hpp), [objective storage](../engine/include/birch/objectives.hpp), animation and sound first. The [existing silverfin](../games/dangerous_cavern/knockwater_scene.cpp) are ambient residents. Hooking a fish needs authoritative state of its own. Keep short public cues such as a bent rod or splash separate from private catch and XP data. Measure the [4,096-byte snapshot limit](../games/dangerous_cavern/campaign_protocol.hpp) at five anglers.

### A specific Birch capability worth testing

[Brook](../games/dangerous_cavern/world.cpp) authors a visual current. [Birch's world contract](../engine/include/birch/world_scene.hpp) uses XZ for its direction and Y for surface turbulence. [ColumnRuntime::liquid_sample](../engine/src/column_runtime.cpp) returns still water for static liquid cells. Treating the visual vector as velocity could send a float vertically. Treating all static liquid as still could leave it motionless in visible rapids.

Try a read-only surface query that returns availability, surface height, horizontal current and turbulence separately. Let the DC float choose a drift speed in metres per second. Sample resident water only and distinguish dry from unavailable. Preserve existing swimming, collision and liquid simulation. Verify still pool, authored rapid, simulated flow, falling sheet and unloaded bank on both the host and client. Start with a shared authored current field in DC if the prototype needs no other engine change.

## First playable tests

Block out the landing, the inn arch, its upper entrance and one bridge before rebuilding every house. Stand at the dock, walk through the arch, climb back up and look down at the same float. A player should be able to follow that route without a marker. Then spend ten minutes with one basket, one easy catch and one fast shoal.

- Can four of five newcomers land a fish unaided in 90 seconds?
- Do at least three voluntarily move to the rapids and explain the cue they followed?
- Can five friends fish the same run, cancel, reconnect and finish with the right inventory and XP? Does a player at the bridge understand what happened below?
- Does someone still choose to cast after filling the journal entry? If the first catch is fun and the tenth is work, simplify the common catch. If the only interesting choice is the basket, revisit the fight and the value of the fish.

Next walk the six doorways from the same dock. Check that only the three launch skills expose player actions. Finish one meal alone and one with friends. Test a full bag, a disconnect during cooking and two players trying to collect the same batch. Confirm that a new cook can start without first training another skill.

These are proposed checks. No new terrain, skill system or engine API has been built or playtested for this study.
