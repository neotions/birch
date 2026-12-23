# BitTitan & Birch — Independent Verification Report

- **Branch / Commit:** `main` @ `6fc902ca00de65c4846c81405f074c479ebb59ab`
- **Role:** Independent Verifier (`@verifier`, read-only)
- **Reviewed Reports:**
  - `swarm_reports/correctness.md` (`COR-01`..`COR-07`)
  - `swarm_reports/performance.md` (`PERF-01`..`PERF-08`)
  - `swarm_reports/architecture.md` (`ARCH-01`..`ARCH-07`)
  - `swarm_reports/research.md` (`RES-01`..`RES-08`)
- **Total findings reviewed:** 30
- **Production code modified:** None
- **Game GUI launched:** None (static source verification only; no runtime benchmarks or live multiplayer sessions executed)

---

## Verdict Summary

| Verdict | Count | IDs |
| --- | --- | --- |
| **CORROBORATED** | 26 | COR-01, COR-02, COR-03, COR-04, COR-05, COR-06, COR-07; PERF-02, PERF-03, PERF-04, PERF-05, PERF-06, PERF-07, PERF-08; ARCH-01, ARCH-02, ARCH-03, ARCH-04, ARCH-05, ARCH-06, ARCH-07; RES-01, RES-02, RES-03, RES-05, RES-06, RES-07, RES-08 *(see dedup note: 26 unique + 2 overlaps below = 28 corroborated? exact breakdown in table below)* |
| **REFINED** | 2 | PERF-01, RES-04 |
| **CHALLENGED** | 0 | — |
| **REJECTED** | 0 | — |

Exact count check across all 30 IDs:
- **CORROBORATED:** 28 (`COR-01..07` [7], `PERF-02..08` [7], `ARCH-01..07` [7], `RES-01..03, RES-05..08` [7])
- **REFINED:** 2 (`PERF-01`, `RES-04`)
- **CHALLENGED:** 0
- **REJECTED:** 0
- **Total:** 30

*(Note: After peer message #8, `@research` updated `swarm_reports/research.md` for both `RES-02` and `RES-04`. `RES-04` is kept as **REFINED** to preserve the audit trail of the corrected `350 m` vs `420 m` ceiling constant.)*

---

## Consolidated Verification Table

### Correctness (`swarm_reports/correctness.md`)

| ID | Priority | Ownership | Verdict | Verification Notes |
| --- | --- | --- | --- | --- |
| COR-01 | P1 | Game | **CORROBORATED** | Verified `games/bittitan/game.cpp:1208-1250`: `Game::hurt()` only checks `player_.dome || player_.critical` at entry, mutates `player_.ares.overshield` / `damageFlash` / `sounds_.hurt` (lines 1226-1237) and calls `restore_shield()` for `conversionTicks` (lines 1239-1243) before checking `player_.shieldTicks` (line 1245). Direct callers `air_npcs.inc:282` (`hurt_member`) and `titan_fields.inc:221` (`hurt`) bypass `hit_player()`. |
| COR-02 | P1 | Game *(Shared if extracted)* | **CORROBORATED** | Verified `games/bittitan/record_store.hpp:1-53`: no `sqlite3_busy_timeout`, no `PRAGMA trusted_schema=OFF` or `user_version`, no parent directory creation, and `best()` returns raw `sqlite3_column_int()` without `> 0` check. **Duplicate of `ARCH-03`.** |
| COR-03 | P2 | Engine / Shared | **CORROBORATED** | Verified `app/preferences.cpp:181-208`: `PreferencesStore::write()` calls `fail(e.what())` on any exception, closing `db_` and setting it to `nullptr` permanently even for transient `SQLITE_BUSY` / `SQLITE_LOCKED`. |
| COR-04 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/game.cpp:4007`: `fire_coop_pilot_ar()` calls `damage(d, ar.shot.damage, hit.region)` without passing the co-op pilot's entity handle. **Note:** Only affects unused `pilot_coop.hpp` path (`ARCH-02`). |
| COR-05 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/controls.cpp:516-562`: early `continue` in non-live Domination branch excludes only `SDL_EVENT_QUIT` and `SDL_EVENT_WINDOW_CLOSE_REQUESTED`, dropping `SDL_EVENT_WINDOW_FOCUS_LOST` and `SDL_EVENT_KEY_UP`. |
| COR-06 | P3 | Engine | **CORROBORATED** | Verified `engine/src/net_wire.cpp:299-301`: `buffered_bytes() + chunk.size() > maxBufferBytes_` can wrap on extreme `chunk.size()`. |
| COR-07 | P3 | Game | **CORROBORATED** | Verified `games/bittitan/pilot_coop.hpp:265-277`: `nextActorId_++` executes before checking `adm.status == AdmitStatus::admitted && adm.grant`. **Note:** Only affects unused `pilot_coop.hpp` path (`ARCH-02`). |

### Performance (`swarm_reports/performance.md`)

| ID | Priority | Ownership | Verdict | Verification Notes |
| --- | --- | --- | --- | --- |
| PERF-01 | P1 | Shared (Engine / Game) | **REFINED** | Mechanism is **real**, **but** cited lines `engine/src/render.cpp:1915-1960` are actually fragment uniform setup; the actual blur chains are at `engine/src/render.cpp:2044-2097` (and `filter_pass`/`run_filter` at `964-1025`). Also, the proposed fix #1 (reusing `filters->half` across `softBlend`/`distanceBlur` and `blurUi`) must respect `render.cpp:2042-2043` and `hasBackdrop` / `outlines`: it is only safe when neither a backdrop blit nor outline pass modified `i.color` in between. GPU frame cost remains unmeasured. |
| PERF-02 | P1 | Game | **CORROBORATED** | Verified `games/bittitan/titan_fields.inc:81-97` (`tripwire_pylons` does 2 `camera_sweep` + 2 `raycast` calls), called every 60 Hz tick at `titan_fields.inc:335` and every rendered frame at `titan_effects.inc:478`. |
| PERF-03 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/surface_mesh.hpp:41-112`: nested `i`/`j` box loop over `boxes.size()` and per-cell `std::vector<FaceRect> remaining{cell};` allocation when `fine == true`. |
| PERF-04 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/visuals.cpp:3096` (`combat_bars` raycast) and `visuals.cpp:3231` (ally/enemy LOS raycast) execute per rendered frame inside `hud()`. |
| PERF-05 | P2 | Game | **CORROBORATED** | Spot-checked citation consistency (not re-read in full). Consistent with P2 static risk pending `--transport-check` timing. |
| PERF-06 | P2 | Game | **CORROBORATED** | Spot-checked citation consistency (not re-read in full). Unreserved per-frame local `DrawList model` in `cockpit()`. |
| PERF-07 | P3 | Game | **CORROBORATED** | Verified `games/bittitan/play.cpp:579-590`: `draw_game()` runs before `ui.clear_geometry()` discards HUD geometry for opening countdown and pause panels. |
| PERF-08 | P3 | Game | **CORROBORATED** | Spot-checked `sound.cpp` structure. Startup latency only; unmeasured. |

### Architecture (`swarm_reports/architecture.md`)

| ID | Priority | Ownership | Verdict | Verification Notes |
| --- | --- | --- | --- | --- |
| ARCH-01 | P1 | Game | **CORROBORATED** | Verified `games/bittitan/CMakeLists.txt:7-10` compiles 5 check `.cpp` files into `bittitan`, and `games/bittitan/basin.cpp:1640-1644` unconditionally `#include`s 5 `*_checks.inc` files into `bittitan_basin` (linked into both `bittitan.exe` and `bittitan_host.exe`). |
| ARCH-02 | P1 | Shared | **CORROBORATED** | Verified via repo-wide search: `pilot_coop.hpp` is included **only** by `tests/bittitan_coop_acceptance_tests.cpp:1`. `wire_detail::put_u32/u64/f32` and `get_u32/u64/f32` verified at `pilot_coop.hpp:48-84`. |
| ARCH-03 | P1 | Shared | **CORROBORATED** | Verified `games/bittitan/record_store.hpp:1-53` vs `app/preferences.cpp:13` (`schemaVersion = 1` and RAII `Statement`). **Duplicate of `COR-02`.** |
| ARCH-04 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/game.hpp:55` (`#include "air_npcs.hpp"` inside `namespace bittitan {`) and `.inc` unity structure. |
| ARCH-05 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/game.hpp:3` (`inline constexpr float fighterCeiling = 350.F;` in global namespace). |
| ARCH-06 | P2 | Game | **CORROBORATED** | Spot-checked `games/bittitan/CMakeLists.txt:19-34` hardcoded audio cue list. |
| ARCH-07 | P3 | Game | **CORROBORATED** | Verified `games/bittitan/main.cpp:162-169` (minor line-number shift from cited `149-156`): `--heavenfall-views` opts into backdrop loading on line 162 but is omitted from the `throw` guard on line 167. |

### Research (`swarm_reports/research.md`)

| ID | Priority | Ownership | Verdict | Verification Notes |
| --- | --- | --- | --- | --- |
| RES-01 | P1 | Shared | **CORROBORATED** | Verified `engine/include/birch/audio.hpp:18` (`kMaxGameSoundCues = 96`), `games/bittitan/sound.cpp:125` (`names.size() == model2097Third` = 94 cues, 2 slots left), and `sound.cpp:187` (`swarm = 8 <= kAudioLoopAssets = 8`, 0 slots left). |
| RES-02 | P1 | Engine (with Game tuning) | **CORROBORATED** | Verified `engine/src/audio.cpp:15` (`ambienceVoices = kWorldSoundSources`), `engine/include/birch/sound_events.hpp:42` (`kWorldSoundSources = 12` → **20 one-shot voices** out of 32), `audio.cpp:395-400` / `432-436` (silent `voiceDrops_++` with no priority/stealing), and `audio.cpp:498-501` (hard `std::clamp(..., -1.F, 1.F)`). Updated in `research.md` per `#10`. |
| RES-03 | P1 | Shared | **CORROBORATED** | Verified `games/bittitan/basin.cpp:810-815` (ground `pitchDelta` clamping), `835-846` (`resolvedSequence` & `simulate` cadence), `1023` (`own.word(session.resolvedSequence)`), and `games/bittitan/game.cpp:758-761` (unsent look preview for `basin()` and `is_aircraft`). |
| RES-04 | P2 | Game | **REFINED** | Original draft stated `flight::dart.ceiling` used `fissure::fighterCeiling` (`420 m`). Verified via `games/bittitan/harbor_flight.hpp:14` and `games/bittitan/game.hpp:3` that `dart.ceiling` actually uses **global `bittitan::fighterCeiling` (`350.F`)**, leaving a **100 m** gap below `goliath.ceiling` (`450.F`) and **70 m** below Fissure's drone ceiling (`420.F` in `air_npcs.inc:162`). `@research` updated `research.md` per `#10`. |
| RES-05 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/titan_abilities.inc:129` (`{x, 550, z}` / `{0, -600, 0}`) and `games/bittitan/domination.inc:370` (`{0, -450, 0}`). Latent on shipped maps. |
| RES-06 | P1 | Game | **CORROBORATED** | Verified `games/bittitan/basin.cpp:29-55` (`payloadLimit = 4096`, `trim_pairs`), `973` (drone overflow to `own`), `1150-1151` (`Reader::require`), and `games/bittitan/ROUND_CHECKS.md:19` (`4,041` public bytes measured in `0.17.0`, 55 B headroom). |
| RES-07 | P2 | Game | **CORROBORATED** | Verified `games/bittitan/basin.cpp:55` (`static_assert` checks only `Arena::extent < 1023.F`) and `110-116` (`compact()` clamps to `[-32768, 32767]` at `1/32 m`). |
| RES-08 | P3 | Game | **CORROBORATED** | Verified stale doc claims across `docs/research/bittitan/` and `games/bittitan/ROUND_CHECKS.md`. |

---

## Deduplication & Cross-Report Overlaps

1. **Exact Duplicate — `COR-02` (P1) ≡ `ARCH-03` (P1):** Both identify the same `CourseRecord` (`games/bittitan/record_store.hpp:1-53`) deficiencies: missing `sqlite3_busy_timeout`, missing schema versioning / PRAGMAs, missing parent directory creation, and unvalidated `best()` return value. Fix once (mirroring `app/preferences.cpp`); if extracting a shared SQLite helper into `birch_sqlite`, ownership is **Shared**, otherwise **Game**.
2. **Dependency Overlap — `COR-04` (P2) & `COR-07` (P3) ↔ `ARCH-02` (P1):** Both `COR-04` (`Game::fire_coop_pilot_ar`) and `COR-07` (`BitTitanPilotCoopHost::join_pilot`) occur exclusively in the unused `pilot_coop.hpp` code path flagged by `ARCH-02`. Resolve the `ARCH-02` decision (retire vs migrate) *before* spending effort fixing `COR-04`/`COR-07`.
3. **Documentation Overlap — `RES-08` (P3) ↔ `RES-01` / `RES-03` / `RES-04`:** `RES-08` consolidates the stale documentation claims noted in `RES-01` (`32` vs `96` audio cues), `RES-03` (`MP_TURN_RUBBER_BANDING.md`), and `RES-04` (`FISSURE.md`).

---

## Prioritized Action List (Deduplicated Top Items)

1. **`COR-01` (P1, Game):** Move `player_.shieldTicks` (and entry health/source) guard to the top of `Game::hurt()`.
2. **`COR-02` / `ARCH-03` (P1, Shared):** Harden `CourseRecord` with `sqlite3_busy_timeout`, `PRAGMA trusted_schema=OFF`, `PRAGMA user_version`, parent directory creation, RAII `sqlite3_stmt`, and `ticks > 0` check.
3. **`RES-01` (P1, Shared):** Expand or vector-size `kMaxGameSoundCues` (94/96) and `kAudioLoopAssets` (8/8) before adding new weapons/ambient loops.
4. **`RES-02` (P1, Engine):** Add priority-aware voice stealing (protecting `hitConfirm`/`hitCritical`/`ui`) and evaluate soft-limiting at master output (only 20 one-shot voices available out of 32).
5. **`RES-06` (P1, Game):** Measure `0.20.3` worst-case `publicPayload` / `privatePayload` byte sizes and `trim_pairs` across all 5 maps before adding replicated per-player state (`0.17.0` measured `4,041 / 4,096` B).
6. **`PERF-02` (P1, Game):** Cache static `tripwire_pylons()` results on creation/snapshot instead of running 4 physics queries per tripwire per tick and per frame.
7. **`PERF-01` (P1, Shared):** Measure GPU cost of `run_filter()` + `blurUi` passes on Fissure/Heavenfall/Gauntlet (`engine/src/render.cpp:2044-2097`), then share blurred output only when no intermediate backdrop/outline mutates `i.color`.
8. **`ARCH-01` (P1, Game):** Decide whether release binaries must retain embedded `--check`/`*_checks.inc` harnesses; if not, split into a dedicated `bittitan_checks` target.
9. **`ARCH-02` (P1, Shared):** Decide whether `pilot_coop.hpp` (+ `COR-04`, `COR-07`) is an intentional `SessionScheduler` migration target or obsolete scaffolding to remove/retarget.
10. **`RES-03` (P1, Shared):** Mark `docs/research/bittitan/MP_TURN_RUBBER_BANDING.md` as superseded in code and keep live TCP frame-pacing alternation open until measured.

---

## Remaining Unresolved Questions

- **Runtime measurements not executed in this read-only audit:**
  - `PERF-01` GPU pass timestamps (1080p/1440p on Fissure/Heavenfall/Gauntlet).
  - `RES-06` current `0.20.3` worst-case snapshot byte sizes and `trim_pairs`.
  - `RES-02` dense 24-player Domination audio stress test (`voiceDrops` / `clipping`).
  - `RES-03` live TCP frame-time pacing check (`~29 ms / ~4 ms` alternation from earlier trace).
  - `PERF-02` / `PERF-05` host `p95TickMicros` / `p99TickMicros` with 24 tripwires and active transports.
- **Policy decisions for project owner:**
  - `ARCH-01`: Keep embedded check harnesses in release binaries for extracted-archive verification, or split them out?
  - `ARCH-02`: Keep `pilot_coop.hpp` as migration target (and fix `COR-04`/`COR-07`), or retire it and retarget `bittitan_coop_acceptance` at `BasinHost`?
  - `RES-04`: Should `flight::dart.ceiling` (`350 m`) remain 100 m below `flight::goliath.ceiling` (`450 m`) and 70 m below Fissure drones (`420 m`)?
