# Dangerous Cavern 0.3.1

Dangerous Cavern is a standalone game in the Birch monorepo, built on Birch 0.6.2.
It has its own start menu, overworld, dungeon instance, and preferences. The Birch Demo picker
and all of its worlds remain separate.

## Windows executable run guide

Open `build/windows-release/Release` from the Birch checkout. Use
`dangerous_cavern.exe`, not one of the `*_review.exe` previews. Keep it beside
`dangerous_cavern_host.exe` and the Release assets, including `world-packs`.

- **Solo:** Open `dangerous_cavern.exe` and choose **Play**. Solo character
  saves are separate from co-op progress.
- **Two clients on one PC:** In the first window, choose **Co-op → Host Local**.
  It starts the separate host and copies the invite. In a second
  `dangerous_cavern.exe` window, choose **Co-op → Join Invite**, paste with
  **Ctrl+V**, and press **Enter**. Both players choose a class and enter Birch
  Brook. Use **Copy Invite** in the co-op menu or **Ctrl+I** in the host
  client's pause menu to copy it again. **Leave Session** only disconnects
  that client; **Stop Local Host** shuts down the host and ends the session.

### Standalone host

From the Release folder in PowerShell:

```powershell
.\dangerous_cavern_host.exe --port 0
```

After Birch Brook and the Descent load, copy the invite printed after
`invite=` into **Co-op → Join Invite** in each game window. Port `0` (the
default) picks an available port. Omit `--ticks` for a persistent process;
stop it with **Ctrl+C** in the host terminal. Guest characters and shared
world progress live in memory until the host stops.

Both hosting paths bind to `127.0.0.1`. This build supports clients on the
same PC, not LAN or internet play.

## Solo and co-op are one game

Co-op is the solo game with a second player, not a second game. The rules (combat,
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
path. The baked world contains the actual voxel occupancy, not a painted sky backdrop.

The town and uphill cave approach lead to the Descent, a three-key dungeon.
The existing Night Shade, potions and base weapon attacks are reused. A
future wand progression will use common, uncommon, rare, epic and legendary tiers;
no tier progression is implemented yet. The starting purple wand is unchanged.

The village runs a full day/night cycle. Press the backtick/tilde key to open
Birch’s console. `time set day` jumps to 08:00 and `time set night` jumps to 22:00. Neither resets the world.

Bring a torch or light your wand before leaving town after dark. Night Shades
and a highwayman appear beyond the village at 19:00 and leave at 06:00, or
immediately if you set the clock to day. Each point of damage you actually deal
awards one XP. Level 2 starts at 83 XP; experience is shown through level 10.

The west ridge path has a signed **Old Cut** fork to a small birch copse.
The daytime Wood Troll patrols the clearing and swings a committed club
strike. Use the mossy granite for cover or back out down the spur; the
troll does not chase into the village or up the cave trail.

## Dungeon

While sprinting on dry ground, tap **Ctrl** to slide with a small burst of
speed. Press **Space** to leave the slide with your momentum. You cannot
stack a new boost until you are back to a normal ground run.

The title menu opens with **Play** focused. Choose a mode with a click or with the arrow keys / D-pad and confirm.
Choose **Play** for Birch Brook or **Dungeon Test** to start directly in the cavern
with every weapon. In Test, **Shift+1**, **Shift+2**, and **Shift+3** use the
Flaming Arrow, Flux Ward, and Keen Strike items respectively. **R** still uses
the chosen class normally. Test inventory and XP are never saved into Play.

The Descent leads from **Wren's Shelf** through **Rain Gallery** to
**Sluice Basin**. Rain Gallery has an optional zipline to the basin switchback.
The sluice wheel controls the lower spillway.

Each of those three rooms has a guarded chest with one guaranteed key and an
independent 50% chance of a bonus weapon. Collect all three keys to open the
boss seal. Beyond it are a dormant portal and a return stone, with no boss
or loot. The Ice Wand is available in Dungeon Test. Returning to Birch Brook
preserves the current run until you quit.

## Character save

One local character slot saves XP on a normal quit and restores it at the next
launch. The world always starts fresh: you return to Birch Brook at 08:00 and
inventory, health, enemies, and world changes are not saved. Dungeon progress resets on quit. There is no autosave timer or save-anywhere command yet.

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

    cmake --build --preset windows-release --target dangerous_cavern

Open `build/windows-release/Release/dangerous_cavern.exe`. The build bakes the game
packs into the same Release directory's `world-packs` and builds
`dangerous_cavern_host.exe` alongside the game on Windows. The CMake install component
`DangerousCavern` copies the game, host and their required assets.

For authored-camera screenshots on the normal renderer, run with
`--frames 120 --capture path.bmp --cavern-preview town|brook|woods|woods-night|valley|mouth|interior|ridge|dungeon|zipline|cistern|quarry|upper-works`.

### Starting discipline and Birch Hearth

Before the world starts, choose Ranger, Mage, or Warrior. Play asks every launch, with your last selection preselected. Your weapon starts in hand; the table holds potions and a torch, not weapons. This grants one starting
ability and sets starting health (Magic 100, Ranged 110, Melee 121), not an equipment restriction. The choice is saved once to the Cavern
profile separately from XP, so an older XP-only profile can choose without
losing progress. The gear stays in the same house for every choice.

Press **R** to use the chosen class ability. Its icon sits beside the action
bar, not in a slot. Hold **Left Alt** to show the pointer and hover on the icon
for details. The active timer appears below Health, separate from cooldown.

- Ranged: **Flaming Arrow** primes the next bow release. A damaging impact
  adds three burn pulses of 3 damage, one second apart. Bow right-click is
  unbound; left-click still draws and only release fires.
- Magic: **Flux Ward** instantly arms a four-second, one-hit ward with a brief
  violet pulse. Right-click a held wand to toggle Wandlight. Stowing the wand
  extinguishes it; Arc Bolt retains its normal cast and damage. Flux is the
  flow of magic, not a separate school.
- Melee: **Keen Strike** makes the next damaging sword hit within seven
  seconds a guaranteed 1.5× critical. A miss or absorbed hit does not spend it.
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
Town, bridge, trail and cave layout stay the same.
