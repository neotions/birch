# JohnMon 0.1 — The Playable Beginning

> **Deprecated prototype.** These instructions are historical. The root desktop build does not register JohnMon. See [build scopes](../../docs/BUILD_SCOPES.md).

A standalone Windows x64 Birch demo. Start in Sunpetal Town, choose a partner and catch your first wild JohnMon on Meadow Path. This is the opening adventure, not all of Eldoria.

## Build and play

From the checkout root after [Birch bootstrap](../../docs/DEVELOPMENT.md):

```powershell
py -3 scripts/native_env.py -- cmake --preset windows-release
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target johnmon
.\build\windows-release\Release\johnmon.exe
```

Keep `johnmon-assets/` beside the executable. There is no world pack, server or external sprite download.

- **Enter / Space** wakes you up, talks to a neighboring character, confirms a choice or advances dialogue. **Esc** backs out of a menu. Close the window to quit.
- **Arrows / WASD** walk or select. Walk down through the bedroom exit, then east to the blue-roofed lab. Walk up to Rowan. Choose Emberfox, Aquafin or Thornbud and battle Alex. A loss heals you; talk to Rowan again for a rematch.
- **1–4** use moves. `+` means strong and `-` resisted. Alex counters your starter's element, but your other moves give you options.
- After winning, leave the lab. Visit the **Center** east of the lab to heal and refill all five capture prisms for free. The bed at home also heals. Follow the path east to Route 1. Walk through tall grass to encounter JohnMon. The west exit returns to town.
- **C** throws a prism in a wild battle. Reduce HP to half or less for a sure catch. **R** runs from a wild encounter. Losing the whole party returns you to the Center, healed.
- **P** opens the party. Browse with arrows and press Enter to swap a healthy member into the lead. The first six fight; further captures enter reserve (24 spaces). Swap reserves in the field only. A battle switch costs a turn. **G** opens the Field Guide. Browse seen and caught records with arrows.
- **F5** saves in the field, **F9** restores from the opening or field, discarding unsaved progress. No autosave. One local `journey.sqlite` in SDL's `Birch/JohnMon` preferences directory (normally `%APPDATA%\Birch\JohnMon`). A new visit cannot overwrite a previous journey; resume with F9 to update that slot. Missing, invalid or externally changed records are not silently overwritten.

## Boundaries and provisional balance

[Design bible excerpts and comparison](DESIGN.md) maps the supplied species, evolution families, opening sequence and Guardian type names to the game. It separates those requirements from the demo's provisional move list and matchup chart.

Like BitTitan this is a game-owned target and SDL3 input loop, not a mode in Fabric or an additional voxel world in the Dangerous Cavern host. Birch provides `Renderer`, `DrawList`, shader compilation and `SaveSlot`. `world.cpp` owns tiles, interactions and the 60 Hz command path. `battle.cpp` resolves turns. `save.cpp` validates game data before replacing the journey. `visuals.cpp` only reads the game. `sprites.hpp` contains 19 individually authored, ID-indexed pixel plates with per-species palettes; battle and guide views share those designs at different scales.

`roster.hpp` is the typed database for #001–019, stats, four moves per species, evolutions and the eight-type matchup chart. The three starter lines evolve at 16 and 36. The included wild links are 010→011 (18), 012→013 (20), 014→015 (22), 016→017 (16) and 017→018 (34). Puddlepop's successor #020 is outside this demo. Only one starter family is obtainable per journey; a full 19/19 guide is not a completion condition.

The following choices are provisional, not final campaign balance:

- Starter level 5, Alex level 3 with the stronger element. Speed plus level orders moves, player wins ties. Type multipliers are 1.5, 1 and 0.75, with integer damage and a minimum of 1. A knockout cancels the other strike.
- A win awards the active lead 10 XP, capture 5 XP. A level costs 10 XP, capped at level 40. An eligible form evolves on level-up. No XP for running or losing.
- Every third step in tall grass triggers an encounter. A seeded start and stride of three cycle through #010–019 before repeating. Wild levels are two below the lead (minimum 2). Capture chance above half HP is 55%. A miss spends one prism and gives the opponent a turn. An invalid throw spends none.
- No later regions, Guardians, side quests, multiplayer, soundtrack or production animation pass. The current animations use idle movement, lunges, impact flashes and a thrown prism.

## Repeatable checks

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target johnmon johnmon_tests save_slot_tests render_tests course_tests fabric
py -3 scripts/native_env.py -- ctest --preset windows-release --output-on-failure -R '^(JohnMon|SaveSlot|render$|course$|validate_fabric$|headless_fabric$|cli$|tooling$)'
.\build\windows-release\Release\johnmon.exe --playcheck build/windows-release/johnmon-walk
```

Use a **new** output directory for each playcheck. The executable feeds scripted SDL key events through the gameplay input handler and fixed ticks, renders the route, writes BMPs and uses a separate test save. It exercises a blocked step, held movement through the home exit, Rowan, Emberfox versus Alex's Aquafin, healing, both directions through the gate, weakening and catching Puddlepop, switching leads, F5, reopening the slot in a fresh game and F9. `guide.bmp` is the restored player's guide; `001.bmp`–`019.bmp` are separate artwork previews, not unlocked entries. `--capture FILE.bmp` renders just the opening.

Local Windows Release verification: 22 selected CTests passed (11 JohnMon, 5 SaveSlot, rendering, course, tooling, CLI and two Fabric checks). The Vulkan playcheck passed; reviewed the town, starter selection, battle and capture frames, restored guide and all numbered previews. This was a scripted run, not a human keyboard playtest or extracted package test. The entire monorepo suite was not run. Pinned clang-format 20.1.8 passed on the JohnMon sources; `py -3 scripts/check.py --format-only` reports existing unrelated formatting violations, including `app/alpha_console.cpp` and `tests/world_transfer_tests.cpp`.
