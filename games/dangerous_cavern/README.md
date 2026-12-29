# Dangerous Cavern 0.22.0

[From Ice to Sea](../../docs/DANGEROUS_CAVERN_0_5_1_PLAN.md) runs on Birch 0.8.0.
The new Brook 16 terrain requires a matching host and client. A character carrying
Strange Matter can jump through the Upfall in solo or multiplayer. Dungeon Test
still allows anyone to cross without changing the campaign character.
Follow the shore to reach the [procedural passages](../../docs/DANGEROUS_CAVERN_0_5_0_PLAN.md#procedural-terrain-in-the-050-preview).
Start a fresh run to roll a new route or pass `--dimension-seed 71` to replay one.

From the mill bridge, follow the road past the well to the flower terraces.
The stone steps turn at the garden and lead up to Larkspur Cottage. Another
lane between the carpenter and the mill climbs to Orchard House.

For the coast, follow the river downstream past the Drowned Orchard. The
planks through the reeds lead to Gullrock Light. Upstream, follow the left
fork through the trees for Rogue's Den, or stay right for Snowcap and the
Bell of Winter. The glacial pass is sealed. The Broken Flume leads back
from the Den to Old Cut.

The white circle at Rogue's Den marks the PvP ring. In multiplayer, direct
attacks can hit another player only if you release from inside the ring and
both of you are inside when the hit lands. The paths around the ring and
the spectator benches are safe from duels.

Player attacks have 25% more room to hit enemies along each axis in solo,
Dungeon Test and multiplayer. Armor still blocks shots. Player hitboxes,
attack ranges and damage stay the same.

Weather moves west to east across Birch Brook and the woods on a six-minute
cycle. Rain reaches the starting house about 78 seconds into the cycle.
The same front sends snow across Snowcap. Listen for the wind to quiet under the eaves and watch for ripples on the brook. In multiplayer, everyone follows the host's clock. Knockwater and
Strange Dimension keep their own skies.

**Feedback** on the Windows title screen takes suggestions and bug reports while the server is online. Choose a tab, write up to 800 characters and click **Send** or press **Ctrl + Enter**. No sign-in is required. The host stores the category, message, game version and receipt time. Leave out personal information. An unconfirmed draft stays in memory until you quit.

**Discord activity** on the title screen is optional and starts off. Click it or press **D** to toggle Rich Presence for this PC. With the Discord desktop app running and activity sharing enabled, friends can see your current activity, area, class, level, elapsed time and co-op group size in that area. The profile links to the itch page. Multiplayer sign-in works with activity sharing off.

If the Windows client closes unexpectedly, press **C** in the error terminal
to copy the report. Press **Q** or **Esc** to close it. You can also view
the report the next time you open the game. Reports are stored under
`%LOCALAPPDATA%\Birch\Diagnostics\dangerous-cavern`. Nothing is sent
automatically. A configured playtest server can offer **S** to send the
displayed report to a separate collector.

Dangerous Cavern is a standalone game in the Birch monorepo.

Middle-click a creature to inspect its health, role and behavior. The panel closes when you lose sight of it.
Each active buff shows its effect and remaining time. In Brook, a finished pan waits while you open the Bag
to free space. Stay by the stove until you collect the Pan fish.

## Field equipment

At combat level 5, tap **E** to throw your class item where you're aiming. Hold **E** to check the landing circle up to 15 metres away. Release to throw or right-click to cancel. On a controller, hold and release the left bumper, or cancel with the east face button. The item recharges on its own and leaves the ten hotbar slots and your **R** ability free.

| Class | Equipment | Effect | Recharge |
| --- | --- | --- | --- |
| Ranger | Impact Bomb | 30 damage on contact within 3 m | 12 s |
| Warrior | Stun Bomb | Stops ordinary enemies within 3.5 m for 2 s. Bosses are immune. | 14 s |
| Mage | Flux Bomb | A glowing orb rests on the ground for 5 s, then bursts once for 40 magic damage within 3 m | 16 s |

If you're in the water, swim toward a low bank. Hold jump as you reach a taller lip to climb out.
It has its own start menu, overworld, dungeon instance, and preferences. The Birch Demo picker
and all of its worlds remain separate.

## Your first afternoon in Birch Brook

Follow the sound of the falls down to the landing. Look for Pixel, the black cat with green eyes. The willow rod stands beside the bait basket. Use **F** to start an activity. These are the default keys. Open **Esc → Controls** to change them.

- **Fishing** · Hold the left mouse button to aim for a ring on open water, then release. Click when the float dips. Hold to reel, easing off when the fish surges. Right-click during the fight to toggle assisted reeling. For a quieter catch, bait the basket and return after 90 seconds.
- **Woodcutting** · Cross to the timber shed. Time your cut as the mark passes the middle, then take the timber to the splitting block. From level 3, a clean split produces straight stock. Trade one at the bench for a permanent cork float.
- **Cooking** · Use Mara's hearth and press Primary when the heat marker reaches gold to turn the fish. Repeat on the second side to collect **Pan fish** in your Bag. Secondary moves the pan between the hot and cool edges. If the Pan fish stack is full, make room in the Bag and press Primary to collect the waiting portions. Mara lends you a practice fish if you arrive empty-handed. At level 5 you can leave a fish with fuel at the rack and collect it after 75 seconds.

Open **B** to see fish by species, wood supplies and prepared food beside your other items. Select a fish and use **Choose for cooking** to pick the ingredient for Mara's hearth or smoker. If that species runs out, the station uses the first fish you have. Select food and press **Enter** to eat out of combat. Press **Backspace**, then **Enter**, to discard one selected supply.

When both players are at the serving counter, select a supply and press **X** to offer one to a friend. They can click the offer in their Bag or press **Y** to accept, even with an empty bag. **B → Stats** shows levels, best catches and the cork float upgrade.

Your skill levels, records and float upgrade carry over. Loose supplies and work in progress belong to the current game or host session. Skills award no combat XP or coins. The forge, apothecary and farm are places to visit.

## Windows executable run guide

Extract the entire Windows ZIP. In a source checkout use `build/windows-release/Release`.
Keep the game and the Discord sign-in helper alongside the assets and world packs.

- **Solo** starts you in Birch Brook on your first visit. Choose **Play** to resume.
- **Multiplayer** joins the shared Discord server. The public `multiplayer.json`
  beside the game contains the server address, public application ID and
  server key fingerprint. **Current server** shows the online count out of five.
  Choose a name, select **Join with Discord**, authorize in your browser and return.
  Your first visit includes class selection. Returning characters resume where
  they left off. If the menu shows a version mismatch, check for updates on
  itch.io. The host also plays through this menu.
- **Hosting** is handled separately by the playtest operator. Players only
  need the client ZIP and Discord.

## Bag and objectives

Press **B** and use **Tab** to switch between Bag, Stats and Objectives. Stats shows your combat level, weapon damage, catches, skill progress and remaining effects. Open **Settings** from the pause menu to adjust walking motion or hide held item details.

With held details visible, aim at a monster and press the middle mouse button to see its health and role below your weapon. Aim away to close the panel. Active buffs show their effect and remaining time on the left.

Every character carries an **Orb of Returning**. Use it from the Bag outside combat to return to Birch Brook. The **Hollow Hart** drops **Strange Matter** directly into each entrant's Bag, including anyone down when the group wins. It takes you to the dry bank facing the portal. The two items recharge separately in 20 real minutes. They take no space from your supplies. If a fight interrupts the glow, the item stays ready.

Press **B** to inspect equipment, equip a weapon or drink a potion. Drag an item to the bar or highlight it and press **1–0** to swap positions. With the controller, use **X**, choose a position, then confirm. Your character remembers all ten positions. Press **J** for objectives and select one to track it. Open the pause menu and use **V** to hide or show the held item details on the right.

## Playing together

Everyone should extract the same multiplayer build. Names allow 1–16 letters
A–Z, digits, single spaces between words, hyphens and underscores. Include at
least one letter or number. The last admitted name is stored in
`coop-name.sqlite3` separately from your solo character. Your teammate's name
and Discord verification check appear when they are nearby and in sight.
Changing your display name leaves your saved character intact.

## Look sensitivity

Press **Esc** during play. Choose **Mouse sensitivity** (L) or **Stick sensitivity** (G).
Pick a preset or enter a whole percentage from 10 to 400 under **Custom**. Each setting
saves locally and applies to solo and co-op. The original speed is 100% for both.

## Solo and co-op are one game

Up to five players can share the campaign. The rules (combat,
items, abilities, XP) run once per world, in solo inside the session and in co-op on
the host. What the player sees and hears is drawn once, by `CavernPresentation`
(`cavern_presentation.hpp`), from a plain `CavernView` that each mode fills in:
solo from the live game, co-op from the host's snapshot.

- Add a visual, sound or HUD feature to `CavernPresentation`, never to
  `session_runtime.hpp` or `campaign_presentation.cpp`. Both of those only translate
  their source into a `CavernView` and hand off.
- Add a field to `CavernView` and both modes must set it, or the build fails.
- `python scripts/check_cavern_presentation.py` (CTest `cavern_presentation_unity`)
  fails if a hook is implemented in both modes without being a hand-off. Its `OPEN`
  list is the work still owed, with reasons; see [Birch 0.6.2](../../docs/RELEASE_0_6_2.md).

## First playable world

See the [world design and acceptance checks](WORLD_DESIGN.md).

Birch Brook is a small medieval village in a mountain basin. The brook, bridges and
village lanes lead to a roughly 300 m outing into the woods. The marked trail leads to an overlook;
the cave is an unmarked discovery on the wooded slope.
The 960 m square terrain occupies 49.4% of Mountain Vista's horizontal area. The
playable window ends inside the surrounding ridges, which use Birch's distant terrain
path. On the overworld, [elevation detail](../../docs/DISTANT_TERRAIN_EXPERIMENT.md)
keeps high ridges stepped and Gullrock's bands visible from the marsh on
Standard. Launch with `--distant-lod fine` to compare the previous view.

On loaded ground, windblown grass keeps its full height as you approach.
The game draws simpler stalks in the distance and staggers their outer
edge between 59 and 64 metres. This changes neither collision nor trail clearance.

From the landing, cross Old Cut bridge and follow the boards through the
Drowned Orchard to Gullrock Light. The other bank leads inland under the
Broken Flume to Rogue's Den. You can also get there by turning left at the
Northbank fork above the mill. In multiplayer, enter the chalk circle to duel.
The path around it is safe for spectators.

Take the right fork across the feeder bridge for the public overlook and the
climb to Snowcap. Pass the cabins and cross the meltwater bridge to reach the
Bell of Winter. The glacier beyond the lake seals the upper pass.

Look for the lantern at the mouth of Knockwater Cave.
Press **F** on a highlighted object to use it. Your equipment and wounds travel with you.

The village runs a full day/night cycle. Press the backtick/tilde key to open
Birch’s console. `time set day` jumps to 08:00 and `time set night` jumps to 22:00. Neither resets the world.

Bring a torch or light your wand before leaving town after dark. Night Shades
and a highwayman appear beyond the village at 19:00 and leave at 06:00, or
immediately if you set the clock to day. Confirmed damage to an eligible
enemy awards one XP per point of health lost. Solo and multiplayer use the
same thresholds. In Knockwater, eligible nearby encounter participants share
combat XP. Existing characters keep their total earned XP, including fractions.
A chime, gold sparks and a brief banner mark each new level through 10.
Each level adds 10% of base maximum health and direct weapon damage.

| Level | XP from previous level | Total XP required |
| ---: | ---: | ---: |
| 1 | 0 | 0 |
| 2 | 166 | 166 |
| 3 | 236 | 402 |
| 4 | 340 | 742 |
| 5 | 480 | 1,222 |
| 6 | 660 | 1,882 |
| 7 | 860 | 2,742 |
| 8 | 1,060 | 3,802 |
| 9 | 1,260 | 5,062 |
| 10 | 1,460 | 6,522 |

The west ridge path has a signed **Old Cut** fork to a small birch copse.
The daytime Wood Troll patrols the clearing and swings a committed club
strike. Use the mossy granite for cover or back out down the spur; the
troll does not chase into the village or up the cave trail.

### High Water

Talk to Nell at the mill stall. Follow Old Cut beyond the troll to the
forester's cabin, then search the flooded prospect and the spring behind
the falling water. Return the manifest to Nell for a permanent discount.
There is also a creel off the path at the fishing bend. Each container
holds coins and a potion for every player. Only chests award coins.
Press **F** at either display to browse. Select a potion and confirm to buy a Healing Potion for four coins
or a Damage Potion for six. High Water lowers each price by one.

## Dungeon

While sprinting on dry ground, tap **Ctrl** to slide with a small burst of
speed. Press **Space** to leave the slide with your momentum. You cannot
stack a new boost until you are back to a normal ground run.

The title menu opens with **Play** focused. Choose a mode with a click or with the arrow keys / D-pad and confirm.
Choose **Play** for Birch Brook or **Dungeon Test** for a temporary level 5 character.
After choosing your class, pick **The Swallow** for the entrance or **The Upfall** for the portal bank.
The **Strange Sword**, **Strange Bow** and **Strange Wand** are included by default.
Choose **Strange only** to start with those three weapons and the usual supplies.
Turn off **Strange Dimension set** for the original models. You can still toggle
any of the seven weapons, or choose **Clear all** to explore with a torch.
Your shield, potions, class equipment and Strange Matter stay available. In Test, **Shift+1**, **Shift+2**, and **Shift+3** use the
Bullseye, Flux Stun, and Special Attack items respectively. **R** still uses
the chosen class normally. Test inventory and XP are never saved into Play. The Ember Wand is part of that test kit. Its bolt leaves a glowing coal where it lands. A second later the coal bursts for 10 extra damage to exposed enemies within 2.5 metres.

### Knockwater Cave

Take a torch from the entrance and follow the water through the Swallow
and the Flutes. Switching to a weapon puts out your torch. Bring a light
into Hanging Wood or stay close to a friend carrying one.

At the optional Fishery, sound the feed hammer and divert the chute. The
fish lead you to Old Knock. The two banks give you a chance to free it.
Return to Ned and press **F** for **Fisher's Supper**. Each player can
claim it once per hunt. It grants 15% more damage for one real hour.
Getting another supper refreshes the timer. Time continues offline.

Use the cage or walk down through the columns of the Sunken Cathedral.
Follow the foam behind the falls to the far bank. Press **F** to drop
the jammed timber across the gap to Whalefall. Follow the roots into
Hanging Wood. The map shows nearby terrain on your current level.

For the optional **Between Two Flecks** quest, look under the upside-down birches in Hanging Wood. Follow the rising leaves to a short stretch of iron. Press **F** to touch it. Check your journal after the hunt. You can investigate the iron without spending a charge of Strange Matter.

Search the four side caches between the Flutes and Hanging Wood. Each has
a 15% chance of unlocking a missing Scimitar, Longbow or Ice Wand.
A successful roll after completing the set gives five extra coins.

Starting from zero, a full 1,499 XP from the main route gets you to
level 5 at the Tarn. Old Knock's extra 420 XP brings you to level 6. The person who
starts the hunt locks the party and the Hart's health for that attempt.
Fallen entrants still share the victory. Active participants get the full
applied damage as XP for direct hits in a shared encounter. A wipe leaves
XP, opened routes and the last checkpoint intact.

Defeat the Hart to open the Upfall. Claim the Ice Wand at the final chest.
At the Upfall, jump forward from the shallow stone step into the opening.
In **Play** or **Multiplayer**, each jumper needs their own Strange Matter.
The jump works even when the Bag item is recharging. The rail story is optional.
A friend without Strange Matter stays on the bank. Dungeon Test bypasses the check.

Once in **Strange Dimension**, walk into the violet light behind the landing
to return to the bank for free. You can also use the Orb of Returning outside
combat. The first crossing is recorded in the Hart journal. A multiplayer
party shares one route for the host session. A fresh host or solo launch
recovers a traveller on the Upfall bank.

The deep passage takes you back.
The entrance bell starts a fresh hunt once everyone there is ready.

## Character save

Solo and Discord characters separately keep class, XP, coins, the shop
discount and permanent equipment. Solo stores these rewards and the
supper expiry in `provisions.sqlite3`. Existing solo victories recorded
in `knockwater.sqlite3` retain their portal, shortcut and Ice Wand.
The multiplayer hunt, shared portal and shortcut last until the host restarts. Your Strange Matter still works after a restart and leaves the next hunt intact. The passage on the bank leads back to the entrance. Solo victories from earlier builds unlock the item on load. Earlier multiplayer saves did not record Hart victories, so those characters earn it on their next kill.

Potions and personal chest claims last for the run, including death,
reconnecting and ringing the bell. A new solo game or host restart resets
them.

Solo records your position and facing in `location.sqlite3` when you quit.
The multiplayer host saves your location on disconnect and periodically while
you play. If you leave inside Knockwater, the game remembers where you entered
from Birch Brook, too. If a passage has closed or the Hart arena is locked,
you resume at the nearest reachable checkpoint. Older characters start in
Birch Brook until they have a saved location. Dungeon Test uses a separate run.

The save database is separate from preferences. Development runs keep both
under `build/dangerous-cavern-profile/`; packaged builds use the platform's
per-user game directory. `--profile DIRECTORY` selects a different profile.
Finite preview/capture runs never update the save. If the save is unreadable,
Cavern stops rather than silently starting over. Its diagnostics point to
`--profile` for starting separately, and the existing file is untouched.


### Ecology references

- [US Forest Service: Bartlett Experimental Forest](https://research.fs.usda.gov/nrs/forestsandranges/locations/bartlett):
  yellow birch, beech and sugar maple in mixed hardwoods, with hemlock in some stands.
- [US Forest Service: Kilkenny wildlife study](https://www.fs.usda.gov/nrs/pubs/jrnl/1990/ne_1990_degraaf_001.pdf#page=2):
  hobblebush and other shade plants, with small rocky streams through the slopes.
- [US Forest Service: Hubbard Brook watershed](https://research.fs.usda.gov/download/treesearch/63549.pdf#page=55):
  coarse gravel-to-boulder streambeds, pools below steps and downed wood.

These are habitat cues, not a reproduction of a real place.

## Local Windows build

After setup, run `py -3 scripts/build.py --scope dc` for the game alone, or
`py -3 scripts/check.py --scope dc` for the game and its checks. Add `--gpu`
for rendering checks. See [build scopes](../../docs/BUILD_SCOPES.md).

Follow [Windows setup](../../docs/DEVELOPMENT.md#windows-1011-x64), then
[build and launch Dangerous Cavern](../../docs/DEVELOPMENT.md#dangerous-cavern).

Open `build/windows-release/Release/dangerous_cavern.exe`. The build bakes the game
packs into the same Release directory's `world-packs` and builds
`dangerous_cavern_host.exe` alongside the game on Windows. The CMake install component
`DangerousCavern` copies the client and its assets. The separate `DangerousCavernHost` component installs the Windows host. When CMake finds
Go 1.24 or newer, it also builds and installs `dangerous_cavern_accounts.exe`
from [services/dcaccounts](../../services/dcaccounts) using the standard library.
Reconfigure after installing Go. The itch packaging script requires this helper.
Run `go test ./...` and `go vet ./...` from that service directory. The tests use
loopback ports, including 51234, and simulated Discord responses. Set `DC_TEST_GAME`
to the absolute path of the Release game before testing to exercise a real
host restart and restoration of XP, class, purse, equipment and quest rewards.

On the designated server PC, run `dangerous_cavern_accounts.exe setup` from
the Release folder to prepare public settings for packaging. The first setup
provisions a private key under the host's Windows profile. Retain that key for
all later builds and keep the complete server folder out of the distribution.

For authored-camera screenshots on the normal renderer, run with
`--frames 120 --capture path.bmp --cavern-preview town|brook|brook-rain|woods|woods-night|valley|marsh|gullrock-approach|gullrock|gullrock-storm|rogues-den|flume|snowcap|snowcap-storm|bell|tarn-ice|mouth|interior|ridge|swallow|flutes|fishery|level-up|old-knock|cathedral|cathedral-pool|cabin|mill|prospect|grotto|whalefall|hanging-wood|tarn|upfall|strange-dimension`.

### Starting discipline and Birch Hearth

Before the world starts, choose Ranger, Mage, or Warrior. Play asks every launch, with your last selection preselected. Your weapon starts in hand; the table holds potions and a torch, not weapons. This grants one starting
ability and sets starting health (Magic 100, Ranged 110, Melee 121), not an equipment restriction. The choice is saved once to the Cavern
profile separately from XP, so an older XP-only profile can choose without
losing progress. The gear stays in the same house for every choice.

Press **R** to use the chosen class ability. Its icon sits beside the action
bar, not in a slot. Hold **Left Alt** to show the pointer and hover on the icon
for details. The active timer appears below Health, separate from cooldown.

The crosshair turns red over enemies, green over NPCs and chests, purple
over other interactions and blue over plants and wildlife.
Hold **right-click** with either bow to preview arrow drop. A dotted gold
ring marks the predicted impact. An open arc marks the end of the arrow's
range. The preview assumes the target stays still. Hold left-click to
draw and release to fire.

- **Bullseye** costs 30 Focus. Rangers recover 5 Focus per second, enough
  to pay for another shot in six seconds. The cooldown is nine seconds.
  Release an arrow within seven seconds of activation for triple flight
  speed, a straight path and a guaranteed 1.5× critical hit. Look for the cyan
  bowstring, glowing arrow and cyan impact ring. The Shortbow takes 400 ms to draw. The Longbow takes
  600 ms and fires a faster, harder-hitting arrow. Rangers also zoom in while aiming.
- **Flux Stun** protects the Mage against one hit for four seconds.
  Blocking a hit stuns the attacker for one second. Right-click a held wand
  to toggle Wandlight. Stowing the wand extinguishes it.
- **Special Attack** guarantees a critical on the Warrior's next damaging sword
  hit within seven seconds. It costs 30 Stamina. The multiplier uses Stamina
  at activation, before payment. It stays at 1.5× through 50%, rises to
  1.75× at 75% and reaches 2× at full Stamina. A miss or absorbed hit
  does not spend it.
  The blade glows while armed. Without a shield, right-click winds up a slower
  swing (317 ms, 40% crit versus the normal 15%). With a shield and sword out,
  right-click raises a brief one-hit block instead.

The wooden shield is beside the sword at Birch Hearth. Pick it up to equip in
the off hand. In the bag (**B**), press **G** to unequip or equip it again.
Flux Sight is no longer part of the starter set. Ranged zipline remains
deferred. XP credits confirmed attack damage, not later burn ticks.

### Valley detail pass (0.0.4)

The existing valley gets sparse texture on meadow grass, woodland floor,
plaster and damp stone. These are Cavern-only tiles layered over the existing
material colors. Spotted jewelweed grows near water, bunchberry along wooded
trail edges, and red squirrels and ruffed grouse move through nearby cover.
They use the same addressable resident entities as the existing wildlife.
In 0.4.5 the upper trail turns between split granite outcrops before the fallen birch and waterfall.
