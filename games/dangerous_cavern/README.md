# Dangerous Cavern 0.0.2

Dangerous Cavern is a standalone game in the Birch monorepo, built on Birch 0.5.8.1.
It launches one continuous world and has its own preferences. The Birch Demo picker
and all of its worlds remain separate.

## First playable world

See the [world design and acceptance checks](WORLD_DESIGN.md).

Birch Brook is a small medieval village in a mountain basin. The brook, bridges and
village lanes lead to a roughly 300 m outing into the woods. The marked trail leads to an overlook;
the cave is an unmarked discovery on the wooded slope.
The 960 m square terrain occupies 49.4% of Mountain Vista's horizontal area. The
playable window ends inside the surrounding ridges, which use Birch's distant terrain
path. The baked world contains the actual voxel occupancy, not a painted sky backdrop.

The town and approach are the first pass. There are no quests, portal or boss yet.
The existing Night Shade, potions and weapons are reused without tuning changes. A
future wand progression will use common, uncommon, rare, epic and legendary tiers;
no tier progression is implemented in 0.0.2. The starting purple wand is unchanged.

The village runs a full day/night cycle. Press the backtick/tilde key to open
Birch’s console. `time set day` jumps to 08:00 and `time set night` jumps to 22:00. Neither resets the world.

Bring a torch from the starter rack if you leave town after dark. Night Shades
and a highwayman appear beyond the village at 19:00 and leave at 06:00, or
immediately if you set the clock to day. Each point of damage you actually deal
awards one XP. Level 2 starts at 83 XP; there are no later levels yet.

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
pack into the same Release directory's `world-packs`; it does not rebuild the original
demo executable. A separate CMake install component named `DangerousCavern` is available
for copying the game's runtime and required assets without Birch Demo worlds.

For authored-camera screenshots on the normal renderer, run with
`--frames 120 --capture path.bmp --cavern-preview town|brook|woods|woods-night|valley|mouth|interior|ridge`.
