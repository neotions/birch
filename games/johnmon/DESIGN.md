# JohnMon 0.1 — source brief and implementation comparison

Source: the user-supplied **JOHNMON: The First Generation – Complete Game World & Creature Design Bible**, Generation 1, pasted with the Birch demo request. The excerpts below retain the supplied wording and numbers, with table spacing normalized. This is the slice used for v0.1, not a replacement for the complete bible. The confirmed demo scope selects the first nine starter-family forms and ten wild species, and Birch rather than the suggested Godot.

## Part 2 — creature design briefs

Source columns: number, JohnMon, original appearance. Compare by number against [roster.hpp](roster.hpp) `roster`, [sprites.hpp](sprites.hpp) `plates`, and `001.bmp` through `019.bmp` from [the rendered playcheck](README.md#repeatable-checks). These are individually drawn low-resolution interpretations of the briefs, not production illustrations.

| # | JohnMon | Original appearance |
|---|---|---|
| 001 | Emberfox | Small orange fox with a flame-shaped tail and oversized ears. |
| 002 | Flarevix | Red fox with glowing paws, fiery cheek markings, and a burning mane. |
| 003 | Pyrodrake | Large fox-dragon with black volcanic scales, blazing wings, and a flaming tail. |
| 004 | Aquafin | Blue aquatic turtle with transparent fins and a bubble-shaped shell. |
| 005 | Maritort | Larger turquoise turtle with coral armor and water jets. |
| 006 | Tidalisk | Massive sea guardian with a deep-blue armored shell and glowing water crystals. |
| 007 | Thornbud | Tiny green deer with leaf ears and a flower growing on its forehead. |
| 008 | Briarhart | Green woodland deer with thorn-covered antlers and a leafy mane. |
| 009 | Elderbloom | Majestic ancient deer with enormous flowering antlers and glowing vines. |
| 010 | Nibblemouse | Brown woodland mouse with oversized teeth and a green leaf on its back. |
| 011 | Gnawmaw | Stocky mouse with enormous buck teeth and wooden armor. |
| 012 | Cindermite | Tiny black beetle with a glowing orange furnace on its back. |
| 013 | Ashcrawler | Armored charcoal-colored insect with molten cracks. |
| 014 | Webblip | Purple round spider with oversized eyes and tiny silk-producing legs. |
| 015 | Silktalon | Elegant purple spider with featherlike silk wings and sharp legs. |
| 016 | Peepwing | Small yellow bird with a fluffy chest and short wings. |
| 017 | Skyruffle | Blue-and-yellow bird with a windswept feather crest. |
| 018 | Stormplume | Large storm bird with lightning-shaped tail feathers. |
| 019 | Puddlepop | Tiny blue blob creature with a water-droplet head. |

## Part 3 — evolution stages

First two columns are the source rows. Last column lists the actual `evolveAt, next` pairs in roster order for forms that can evolve in this build. `JohnMonRoster.EveryEvolutionAndLevelCap` checks before and at each threshold and exercises both steps of all three starter lines.

| Evolution family | Evolution stages | v0.1 pairs |
|---|---|---|
| Starter Flame | 001 → 002 at Lv. 16 → 003 at Lv. 36 | 16,2; 36,3 |
| Starter Tide | 004 → 005 at Lv. 16 → 006 at Lv. 36 | 16,5; 36,6 |
| Starter Grove | 007 → 008 at Lv. 16 → 009 at Lv. 36 | 16,8; 36,9 |
| Woodland mouse | 010 → 011 at Lv. 18 | 18,11 |
| Fire insect | 012 → 013 at Lv. 20 | 20,13 |
| Spider | 014 → 015 at Lv. 22 | 22,15 |
| Birds | 016 → 017 at Lv. 16 → 018 at Lv. 34 | 16,17; 34,18 |
| Water blob | 019 → 020 at Lv. 18 | Deferred: #020 is outside the selected roster. |

## Parts 4, 5 and 7 — opening and encounters

Part 4 encounter index: “Starting meadow    010–030”. Part 7: “1    Meadow Path    First wild encounters and tutorials”. The recommended v0.1 milestone calls for “The first 10 wild encounters.” The confirmed slice therefore uses **010–019**, not the full habitat range. `JohnMon.TenEncountersNoRerolls` exercises all ten across saves.

Part 5 opening storyline:

> 1. The player wakes up in their home.
> 2. Professor Rowan sends a message asking them to visit the laboratory.
> 3. The professor introduces the JohnMon world.
> 4. The player chooses Emberfox, Aquafin, or Thornbud.
> 5. The professor gives the player five capture devices.
> 6. A rival arrives and challenges the player to their first battle.
> 7. The player enters Route 1 and catches their first wild JohnMon.
>
> First rival: Alex.
>
> Alex chooses the starter that has a type advantage over yours.

The wake-up screen presents Rowan's message. [world.cpp](world.cpp) handles the home, town, lab, Center, gate, meadow, choice and five prisms. [battle.cpp](battle.cpp) `startFight` selects Alex's counter; `JohnMon.CounterPicksAndRivalVictory` checks all three, including the type advantage. The rendered walkthrough follows Emberfox through that sequence.

## Parts 6 and 10 — types, moves and matchups

Part 6 names the eight types in these headings:

> 1. Cinder – Flame Guardian
> 2. Marina – Tide Guardian
> 3. Briar – Grove Guardian
> 4. Granite – Stone Guardian
> 5. Zephyr – Gale Guardian
> 6. Volt – Volt Guardian
> 7. Glacia – Frost Guardian
> 8. Umbra – Shade Guardian

Part 10 requires “Eight elemental types and matchup rules.” Its example database row specifies “Type    Flame” for Emberfox, “Moves    Four available moves” and “To be balanced” for HP, Attack, Defense and Speed. The bible **does not supply** a four-move learnset per species, move powers, a numeric matchup matrix or individual wild-species typings. The Guardian reward abilities in Part 6 are not starter moves. The following is the demo's **provisional implementation**, not quoted design data:

- `Type` and `typeNames` use the eight names above in that order. The three lines follow the Part 3 family labels. For Part 5, Alex picks Aquafin against Emberfox (Tide beats Flame), Thornbud against Aquafin (Grove beats Tide), and Emberfox against Thornbud (Flame beats Grove).
- `moves` defines Coal kick, Riptide, Leaf lance, Rock roll, Tailwind, Spark, Cold snap and Dusk bite at power 12 in type order, plus Pebble (Stone 6), Breeze (Gale 8), Glint (Volt 8) and Shade tap (Shade 5). `Species::skills` selects four distinct entries for each ID. `JohnMonRoster.NumberedArtAndMoves` checks the names, art IDs, move slots, type coverage and chart bounds.
- `chart` uses the **move** type to attack the target species' type. Strong means 150%, resisted 75%, otherwise 100%. The complete non-neutral entries are below. See `damage` for rounding and the [README](README.md#boundaries-and-provisional-balance) for XP, levels, capture and retry rules.

| Move type | Strong against | Resisted by |
|---|---|---|
| Flame | Grove, Frost | Flame, Tide, Stone |
| Tide | Flame, Stone | Tide, Grove |
| Grove | Tide, Stone | Flame, Grove, Gale |
| Stone | Flame, Gale, Volt | Grove, Stone |
| Gale | Grove, Shade | Stone, Gale, Volt |
| Volt | Tide, Gale | Stone, Volt |
| Frost | Grove, Gale | Flame, Tide, Frost |
| Shade | Volt, Frost | Shade |
