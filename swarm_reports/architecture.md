# BitTitan & Birch — Architecture & Cleanup Review

- **Branch / Commit:** `main` @ `6fc902ca00de65c4846c81405f074c479ebb59ab`
- **Scope:** `games/bittitan` and linked Birch libraries (`birch_physics`, `birch_render`, `birch_net`, `birch_identity`, `birch_audio_device`, `birch_preferences`, `birch_sqlite`)
- **Mode:** Read-only audit (no production code modified, no GUI launched)

---

## Findings

### ARCH-01 — Test and verification harnesses are compiled directly into production binaries
- **Priority:** P1
- **Ownership:** Game
- **Confidence:** High
- **Verification method:** Static inspection of `games/bittitan/CMakeLists.txt`, `games/bittitan/basin.cpp`, `games/bittitan/game.hpp`, `games/bittitan/basin.hpp`, and `games/bittitan/host_main.cpp`.
- **Source locations & evidence:**
  - `games/bittitan/CMakeLists.txt:7-10` — Shipping `bittitan` executable compiles five test/check translation units directly:
    ```cmake
    add_executable(bittitan EXCLUDE_FROM_ALL
      main.cpp play.cpp controls.cpp menu_pages.cpp visuals.cpp capture.cpp sound.cpp loadout.cpp
      game_checks.cpp control_replay.cpp controls_checks.cpp course_checks.cpp
      domination_controls_check.cpp)
    ```
  - `games/bittitan/basin.cpp:1640-1644` — `bittitan_basin` static library (linked into both `bittitan.exe` and `bittitan_host.exe`) unconditionally `#include`s five check files (3,600+ lines combined):
    ```cpp
    #include "domination_checks.inc"
    #include "transport_checks.inc"
    #include "fissure_checks.inc"
    #include "heavenfall_checks.inc"
    #include "snapshot_checks.inc"
    ```
  - `games/bittitan/game.hpp:870-873` and `games/bittitan/basin.hpp:67-69,115-117` grant `friend` access to `check_transports()`, `check_fissure()`, and `check_heavenfall()`.
- **Impact:**
  - Inflates production binaries (`bittitan.exe` and server `bittitan_host.exe`) with >7,000 lines of check code and fixtures (`domination_checks.inc` alone is 2,128 lines; `game_checks.cpp` is 1,363 lines; `controls_checks.cpp` is 876 lines; `domination_controls_check.cpp` is 702 lines; `course_checks.cpp` is 599 lines).
  - Increases attack surface / binary size and blurs the boundary between shipping runtime and test harness.
  - Forces `game.hpp` and `basin.hpp` to expose private internals to test functions via `friend`.
- **Proposed fix (minimal, incremental):**
  1. Move `domination_checks.inc`, `transport_checks.inc`, `fissure_checks.inc`, `heavenfall_checks.inc`, and `snapshot_checks.inc` out of `basin.cpp` into a separate `bittitan_checks` static/test target (or guard behind a CMake option like `BITTITAN_ENABLE_CHECKS`).
  2. Split `game_checks.cpp`, `controls_checks.cpp`, `course_checks.cpp`, and `domination_controls_check.cpp` into a dedicated `bittitan_checks` executable registered with CTest, keeping release binaries lean.

---

### ARCH-02 — `bittitan_coop_acceptance` tests an unused wire protocol (`pilot_coop.hpp`) and duplicates `birch/net_wire.hpp`
- **Priority:** P1
- **Ownership:** Shared
- **Confidence:** High
- **Verification method:** Cross-repository search for `pilot_coop.hpp` across `games/`, `tests/`, `engine/`, `app/`; inspection of `games/bittitan/pilot_coop.hpp` vs `games/bittitan/domination_wire.inc` vs `engine/include/birch/net_wire.hpp`.
- **Source locations & evidence:**
  - `pilot_coop.hpp` is referenced **only** by `tests/bittitan_coop_acceptance_tests.cpp:1`. Neither `bittitan.exe` nor `bittitan_host.exe` includes or uses it.
  - `games/bittitan/pilot_coop.hpp:26-30` defines a separate command enum (`PilotCommand::move_input = 201`, `fire_ar = 202`, `reload_ar = 203`) built on `birch::net::SessionScheduler`.
  - `games/bittitan/pilot_coop.hpp:48-84` hand-rolls `wire_detail::put_u32`, `put_u64`, `put_f32`, `get_u32`, `get_u64`, `get_f32` instead of reusing `birch/net_wire.hpp` (`engine/include/birch/net_wire.hpp:46-65`).
  - Meanwhile, the shipping multiplayer protocol lives in `games/bittitan/domination_wire.inc` (using `Writer`/`Reader` bit-packing and `BasinHost`/`BasinClient`).
- **Impact:**
  - **False confidence:** `bittitan_coop_acceptance` passing in CTest does not exercise the shipping `BasinHost`/`domination_wire.inc` multiplayer path.
  - **Protocol duplication:** Three separate wire encoding implementations exist across the repo (`birch/net_wire.hpp`, `pilot_coop.hpp`, `domination_wire.inc`).
- **Proposed fix (minimal, incremental):**
  1. Decide and document whether `pilot_coop.hpp` is an intentional migration target toward `birch::net::SessionScheduler` or obsolete scaffolding.
  2. If obsolete, remove `pilot_coop.hpp` and retarget `bittitan_coop_acceptance_tests.cpp` at `BasinHost`/`BasinClient`.
  3. If intentional, share the low-level LE serialization helpers from `birch/net_wire.hpp` and label the test target clearly so reviewers do not confuse it with shipping Domination/City Roam coverage.

---

### ARCH-03 — `CourseRecord` (`record_store.hpp`) bypasses `birch_preferences` and lacks SQLite safety contracts
- **Priority:** P1
- **Ownership:** Shared
- **Confidence:** High
- **Verification method:** Static inspection of `games/bittitan/record_store.hpp`, `games/bittitan/main.cpp:238-241`, and `app/preferences.cpp:1-120`.
- **Source locations & evidence:**
  - `games/bittitan/record_store.hpp:7-22`:
    ```cpp
    // Keep only the quickest adjusted finish, including concurrent game sessions.
    class CourseRecord {
        sqlite3 *db_{};
      public:
        explicit CourseRecord(const std::filesystem::path &file) {
            auto path = file.empty() ? std::string(":memory:") : birch::path_to_utf8(file);
            if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK ||
                sqlite3_exec(db_,
                             "CREATE TABLE IF NOT EXISTS course_best(id INTEGER PRIMARY KEY,ticks "
                             "INTEGER NOT NULL)",
                             nullptr, nullptr, nullptr) != SQLITE_OK) {
                std::cerr << "Gauntlet record unavailable\n";
                sqlite3_close(db_);
                db_ = nullptr;
            }
        }
    ```
  - `games/bittitan/record_store.hpp:29-39`: `best()` returns raw `sqlite3_column_int(stmt, 0)` without checking `ticks > 0` or validating bounds against corruption.
  - Contrast with `app/preferences.cpp:13`, which already defines `constexpr int schemaVersion = 1;` and uses RAII `Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>`.
- **Impact:**
  - Despite the comment promising support for *"concurrent game sessions"*, there is **no `sqlite3_busy_timeout`**, so concurrent reads/writes between two `bittitan.exe` processes can immediately fail with `SQLITE_BUSY` and silently drop a player's personal best.
  - No `PRAGMA user_version` schema versioning makes future table migrations error-prone.
  - Does not ensure `file.parent_path()` exists before calling `sqlite3_open`.
  - Corrupted/negative stored `ticks` values are returned directly to gameplay/UI.
  - Directly couples `games/bittitan` to raw `<sqlite3.h>` alongside `birch_preferences`.
- **Proposed fix (minimal, incremental):**
  1. Add `sqlite3_busy_timeout(db_, 2000)` (or WAL mode) and `PRAGMA user_version = 1` check in `CourseRecord`.
  2. Validate `ticks > 0` in `best()` and return `0` on invalid/corrupt rows.
  3. Use RAII for `sqlite3_stmt` (matching `app/preferences.cpp`) and create `file.parent_path()` if non-empty.
  4. Long-term, consider extracting a minimal SQLite helper into `birch_sqlite` so games don't reimplement connection/versioning boilerplate.

---

### ARCH-04 — Deeply nested `.inc` unity-style inclusion graph across oversized translation units
- **Priority:** P2
- **Ownership:** Game
- **Confidence:** High
- **Verification method:** Automated `#include "*.inc"` scan and file line-count audit across `games/bittitan/`.
- **Source locations & evidence:**
  - Top translation units exceed several thousand lines via textual `#include "*.inc"` aggregation (50+ `.inc` includes across the directory):
    - `visuals.cpp` (4,437 lines) includes `air_models.inc`, `transport_models.inc`, `air_hud.inc`, `award_hud.inc`, `domination_hud.inc`, `strike_view.inc`, `titan_effects.inc`, `heavenfall_view.inc`, `fissure_view.inc`, `round_view.inc`.
    - `game.cpp` (3,996 lines) includes `air_npcs.inc`, `airspace.inc`, `titan_abilities.inc`, `titan_fields.inc`, `city_combat.inc`, `domination.inc` (which in turn includes `grunt_packs.inc`, `pilot_spawn.inc`, `transports.inc`; and `air_npcs.inc` includes `domination_air.inc`).
    - `city.cpp` (2,379 lines) includes `downtown_detail.inc`, `headquarters.inc`, `eden_city.inc` (7 more `.inc` files), `heavenfall.inc` (7 more `.inc` files, one nested another level to `heavenfall_concourse.inc`), and `fissure.inc` (7 more `.inc` files).
    - `basin.cpp` (1,627 lines) includes `domination_wire.inc` plus 5 `*_checks.inc` files.
  - `game.hpp:55` `#include "air_npcs.hpp"` **inside** `namespace bittitan {`, making header inclusion order-sensitive and invalid if included elsewhere.
- **Impact:**
  - Slow incremental rebuilds: touching any single map tile detail or HUD tweak recompiles the entire 4,000+ line TU.
  - Name collisions and accidental coupling between unrelated subsystems sharing the same anonymous namespace.
  - Individual subsystems (HUD, wire, map builders, titan abilities) cannot be compiled or unit-tested in isolation.
- **Proposed fix (minimal, incremental):**
  1. Do not attempt a big-bang rewrite. First move `#include "air_npcs.hpp"` out of `namespace bittitan {` in `game.hpp`.
  2. When touching a cohesive `.inc` module (e.g., `domination_wire.inc`, `eden_city.inc`, `fissure.inc`, `heavenfall.inc`), convert one map or subsystem at a time into a normal `.cpp` + `.hpp` pair added to `bittitan_basin`.

---

### ARCH-05 — Header hygiene, global namespace leakage, and fragile relative include/path assumptions
- **Priority:** P2
- **Ownership:** Game
- **Confidence:** High
- **Verification method:** Static inspection of `games/bittitan/game.hpp`, `games/bittitan/controls_checks.hpp`, and `games/bittitan/main.cpp`.
- **Source locations & evidence:**
  - `games/bittitan/game.hpp:3` declares `inline constexpr float fighterCeiling = 350.F;` in the **global namespace** before any `#include` or `namespace bittitan {`.
  - `games/bittitan/controls_checks.hpp:2` uses `#include "../../app/preferences.hpp"` and `games/bittitan/main.cpp:1` uses `#include "../shared/identity/discord_oauth.hpp"` — fragile relative paths that bypass CMake include directories.
  - `games/bittitan/main.cpp:125`:
    ```cpp
    const auto checkout = assets.parent_path().parent_path().parent_path().parent_path();
    ```
    Hardcodes an exact 4-level directory depth to locate `games/bittitan/CMakeLists.txt`.
- **Impact:**
  - Global constant `fighterCeiling` risks ODR/name collisions with other headers.
  - Relative `../../` includes couple file layout directly to source files instead of CMake target boundaries.
  - The 4-level `parent_path()` chain silently breaks if the build output layout ever shifts.
- **Proposed fix (minimal, incremental):**
  1. Move `fighterCeiling` inside `namespace bittitan`.
  2. Add proper `target_include_directories` / PUBLIC includes on `birch_preferences` and `birch_identity` so callers include `"birch/..."` or `"preferences.hpp"` cleanly.
  3. Read the checkout path from `birch-development-root.txt` (which `main.cpp:127` already checks for existence!) instead of chaining four `.parent_path()` calls.

---

### ARCH-06 — Repeated map-builder helpers, ambient CMake variables, and duplicated audio cue list
- **Priority:** P2
- **Ownership:** Game
- **Confidence:** Medium-High
- **Verification method:** Regex scan of helper definitions across `eden*`, `fissure*`, `heavenfall*`, `downtown*`, `kilnworks*`, `headquarters*`; inspection of `games/bittitan/CMakeLists.txt`.
- **Source locations & evidence:**
  - Identical helper signatures recur across multiple map `.inc` files (in local/anonymous or per-map namespaces): `void district` (3x), `void terraces` (3x), `inline Vec3 route` (3x), `void duct` (2x), `void aqueduct` (2x), `void tower` (2x), `void freight` (2x), `void canopy` (2x), `void planter` (2x), `void pane` (2x), `void railing` (2x), `void facet` (2x), `float noise` (2x), `inline constexpr std::array<Vec3, 5> objectives` (2x).
  - `games/bittitan/CMakeLists.txt:79-80,85` depends on undeclared parent-scope variables `${account_dir}` and `${account_sources}` rather than explicit parameters or target properties.
  - `games/bittitan/CMakeLists.txt:19-34` hardcodes 97 audio cue names separately from `games/bittitan/audio.py` (which uses `Clip(...)` and f-strings to generate `.wav` files). Adding or renaming a cue requires editing both files in lockstep.
- **Impact:**
  - Map geometry helpers and noise functions drift subtly across maps.
  - `games/bittitan/CMakeLists.txt` cannot be read or maintained in isolation without knowing root-CMake variable names.
  - Drift between `audio.py` and `CMakeLists.txt` can cause missing runtime audio cues or stale build outputs.
- **Proposed fix (minimal, incremental):**
  1. Extract shared geometry primitives (e.g., `noise`, `railing`, `canopy`, `planter`) into a small internal header only when editing those maps.
  2. Document or pass `account_dir` / `account_sources` explicitly via CMake cache/option variables or a helper macro.
  3. Add a lightweight `--list-cues` mode or build check verifying `audio.py`'s generated filenames match the `CMakeLists.txt` cue list.

---

### ARCH-07 — Missing backdrop failure check for `--heavenfall-views` in `main.cpp`
- **Priority:** P3
- **Ownership:** Game
- **Confidence:** High
- **Verification method:** Static inspection of `games/bittitan/main.cpp:149-156`.
- **Source locations & evidence:**
  - `games/bittitan/main.cpp:149-156`:
    ```cpp
    if (!capture || domViews || option == "--heavenfall-views" || option == "--fissure-views") {
        unsigned slot = 0;
        for (const auto &view : mapViews) {
            if (renderer.set_backdrop(++slot, assets / view.image))
                continue;
            if (domViews || controlsCheck || menus || option == "--fissure-views")
                throw std::runtime_error("Missing map view: " + std::string(view.image));
            std::cerr << "Could not load " << view.image << '\n';
        }
    }
    ```
- **Impact:**
  - `--heavenfall-views` explicitly opts into loading map backdrops on line 149, yet silently logs to `stderr` instead of throwing when a backdrop PNG is missing (unlike `--fissure-views` and `domViews`).
- **Proposed fix (minimal, incremental):**
  - Include `option == "--heavenfall-views"` in the `throw` guard on line 153.

---

## Areas Checked with No Defect Found

- **Engine-vs-game boundary (`engine/`):** Searched `engine/` (`*.hpp`, `*.h`, `*.cpp`, `*.inl`, `*.lua`, `*.frag`, `*.vert`) for BitTitan, map, and mode identifiers (`bittitan`, `domination`, `eden`, `fissure`, `heavenfall`, `gauntlet`, `kilnworks`). No BitTitan policy, names, or hardcoded assumptions leak into engine runtime code. The only references in `engine/include/birch/net_session.hpp:119,134` are explanatory comments noting that `SessionScheduler` supports both 120 Hz WorldPlay and 60 Hz game-owned loops (BitTitan).
- **CMake audio cue uniqueness:** All 97 cue names in `games/bittitan/CMakeLists.txt:19-31` are unique (0 duplicates).
- **Material tile references:** Every PNG in `games/bittitan/materials/` is referenced in `games/bittitan/CMakeLists.txt:41-42`.

---

## Unresolved Questions

1. Is `games/bittitan/pilot_coop.hpp` (and `bittitan_coop_acceptance_tests.cpp`) intentionally preserved as the next-generation `SessionScheduler` coop migration path, or is it obsolete scaffolding?
2. Is compiling `--check`, `--playtest`, `--domination-check`, and `*_checks.inc` into the release `bittitan.exe` / `bittitan_host.exe` binaries an intentional requirement for validating extracted release archives?
3. Does `audio.py` dynamically generate any `.wav` files (via f-strings) that are omitted from the 97-entry `foreach(cue ...)` list in `games/bittitan/CMakeLists.txt`? (We did not execute `audio.py` during this read-only audit.)
