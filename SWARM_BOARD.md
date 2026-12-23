# BitTitan & Birch Independent Engineering Review — SWARM BOARD

- **Branch:** `main`
- **Commit:** `6fc902ca00de65c4846c81405f074c479ebb59ab`
- **Scope:** `games/bittitan` (Bit Titans 0.20.3) and the Birch systems it links (`birch_physics`, `birch_render`, `birch_net`, `birch_identity`, `birch_audio_device`, `birch_preferences`, `birch_sqlite`).
- **Constraints:** Read-only on production code. No commits, no pushes, no launching the game. Verified via `git status --short`: only `SWARM_BOARD.md` and `swarm_reports/` added.
- **Standards:** [docs/ENGINEERING_STANDARDS.md](docs/ENGINEERING_STANDARDS.md)
- **Verification Summary:** 30 findings reviewed — **28 CORROBORATED**, **2 REFINED** (`PERF-01`, `RES-04`), **0 CHALLENGED**, **0 REJECTED**.

## Agents & Reports

| Agent | Area | Report | Findings | Status |
| --- | --- | --- | --- | --- |
| `correctness` | Gameplay, sim, MP/snapshots, lifetimes, storage, controls | [swarm_reports/correctness.md](swarm_reports/correctness.md) | 7 (2 P1, 3 P2, 2 P3) | done |
| `performance` | Frame hot paths, rendering, physics, audio, allocations, I/O | [swarm_reports/performance.md](swarm_reports/performance.md) | 8 (2 P1, 4 P2, 2 P3) | done |
| `architecture` | Engine-vs-game boundary, ownership, `.inc` structure, CMake, tests | [swarm_reports/architecture.md](swarm_reports/architecture.md) | 7 (3 P1, 3 P2, 1 P3) | done |
| `research` | Open MP, audio, traversal, snapshot, and doc-drift questions | [swarm_reports/research.md](swarm_reports/research.md) | 8 (4 P1, 3 P2, 1 P3) | done |
| `verifier` | Independent read-only review, challenges, and deduplication | [swarm_reports/verifier.md](swarm_reports/verifier.md) | 30 reviewed | done |

## Findings Register

| ID | Title | Agent | Priority | Status | Ownership | Independent Review | Report |
| --- | --- | --- | --- | --- | --- | --- | --- |
| COR-01 | `Game::hurt()` mutates Ares overshield and triggers conversion heal before checking `player_.shieldTicks` | `correctness` | P1 | open | Game | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-02 | `CourseRecord` lacks busy timeout, schema versioning, safety PRAGMAs, and value validation *(dup of ARCH-03)* | `correctness` | P1 | open | Game / Shared | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-03 | `PreferencesStore::write()` permanently disables persistence on any transient SQLite error | `correctness` | P2 | open | Engine / Shared | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-04 | `Game::fire_coop_pilot_ar()` attributes hits to solo `pilot_` instead of firing co-op pilot *(depends on ARCH-02)* | `correctness` | P2 | open | Game | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-05 | Non-live Domination event branch drops `SDL_EVENT_WINDOW_FOCUS_LOST` and `SDL_EVENT_KEY_UP` | `correctness` | P2 | open | Game | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-06 | `FrameStreamReader::push_bytes()` buffer capacity check can wrap around on extreme `chunk.size()` | `correctness` | P3 | open | Engine | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| COR-07 | `BitTitanPilotCoopHost::join_pilot()` increments `nextActorId_` on rejected admissions *(depends on ARCH-02)* | `correctness` | P3 | open | Game | CORROBORATED | [correctness.md](swarm_reports/correctness.md) |
| PERF-01 | Redundant multi-pass blur filter chains per frame (`engine/src/render.cpp:2044-2097`) | `performance` | P1 | open | Shared | REFINED | [performance.md](swarm_reports/performance.md) |
| PERF-02 | Static tripwire pylons recomputed via 4 physics queries per tripwire every tick and every frame | `performance` | P1 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-03 | O(N²) hidden-face removal and inner-loop allocations in `emit_surfaces()` | `performance` | P2 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-04 | Per-frame Jolt raycasts inside HUD / radar rendering (`visuals.cpp:3096, 3231`) | `performance` | P2 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-05 | Synchronous 48-iteration transport route search on 60 Hz tick | `performance` | P2 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-06 | Unreserved per-frame `DrawList` allocation and rebuild in `cockpit()` | `performance` | P2 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-07 | `draw_game()` builds UI geometry immediately cleared in `play.cpp` | `performance` | P3 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| PERF-08 | Synchronous startup audio synthesis and sequential WAV loading | `performance` | P3 | open | Game | CORROBORATED | [performance.md](swarm_reports/performance.md) |
| ARCH-01 | Test and verification harnesses compiled directly into production binaries (`bittitan`, `bittitan_host`) | `architecture` | P1 | open | Game | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-02 | `bittitan_coop_acceptance` tests unused `pilot_coop.hpp` wire protocol duplicating `birch/net_wire.hpp` | `architecture` | P1 | open | Shared | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-03 | `CourseRecord` (`record_store.hpp`) bypasses `birch_preferences` and lacks SQLite safety contracts *(dup of COR-02)* | `architecture` | P1 | open | Shared | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-04 | Deeply nested `.inc` unity-style inclusion graph across oversized translation units | `architecture` | P2 | open | Game | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-05 | Header hygiene, global namespace leakage (`fighterCeiling`), and fragile relative include assumptions | `architecture` | P2 | open | Game | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-06 | Repeated map-builder helpers, ambient CMake variables, and duplicated audio cue list | `architecture` | P2 | open | Game | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| ARCH-07 | Missing backdrop failure check for `--heavenfall-views` in `main.cpp:162-169` | `architecture` | P3 | open | Game | CORROBORATED | [architecture.md](swarm_reports/architecture.md) |
| RES-01 | Audio cue bank nearly full (94/96 in `kMaxGameSoundCues`) and loops full (8/8 in `kAudioLoopAssets`) | `research` | P1 | open | Shared | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-02 | `AudioMixer` drops voices silently (20 one-shot voices of 32) with no priority/stealing and hard-clips at ±1.0 | `research` | P1 | open | Engine | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-03 | `MP_TURN_RUBBER_BANDING.md` is stale: `resolvedSequence` ACK and pitch-limit clamping already landed | `research` | P1 | open | Shared | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-04 | `FISSURE.md` diverges from shipped geometry; `dart.ceiling` uses global `350 m` (100 m below Goliath, 70 m below Fissure drones) | `research` | P2 | open | Game | REFINED | [research.md](swarm_reports/research.md) |
| RES-05 | Overhead strikes and Titan drops use hardcoded vertical probe bounds (`y = 550`, `-450` depth) | `research` | P2 | open | Game | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-06 | `basin.cpp` snapshot budget relies on dynamic `trim_pairs` (`4,041 / 4,096` B measured in 0.17.0) | `research` | P1 | open | Game | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-07 | Compact coordinate encoding (`1/32 m` int16) silently clamps positions outside `[-1024, +1023.96875] m` | `research` | P2 | open | Game | CORROBORATED | [research.md](swarm_reports/research.md) |
| RES-08 | Multiple stale version/content claims across BitTitan docs *(consolidates doc drift from RES-01/03/04)* | `research` | P3 | open | Game | CORROBORATED | [research.md](swarm_reports/research.md) |

## Deduplication & Overlaps

1. **Exact Duplicate:** `COR-02` (P1) ≡ `ARCH-03` (P1) — same `CourseRecord` (`games/bittitan/record_store.hpp:1-53`) SQLite safety/validation gaps. Fix once.
2. **Dependency Overlap:** `COR-04` (P2) and `COR-07` (P3) occur exclusively in unused `pilot_coop.hpp` (`ARCH-02`). Decide `ARCH-02` before fixing `COR-04`/`COR-07`.
3. **Documentation Overlap:** `RES-08` (P3) consolidates doc drift also noted in `RES-01`, `RES-03`, and `RES-04`.

## Unresolved Questions

- **Runtime measurements not executed (static review only, no GUI launch):**
  - `PERF-01`: GPU pass timings for `run_filter()` / `blurUi` at 1080p/1440p on Fissure, Heavenfall, and Gauntlet.
  - `RES-06`: Current `0.20.3` worst-case `publicPayload` / `privatePayload` byte sizes and `trim_pairs` frequency under 24-player + drone load.
  - `RES-02`: Dense 24-player Domination audio stress test (`voiceDrops` and clipping behavior).
  - `RES-03`: Live TCP frame-time pacing alternation (`~29 ms / ~4 ms` from earlier trace).
  - `PERF-02` / `PERF-05`: Host `p95TickMicros` / `p99TickMicros` with 24 tripwires and active transport route searches.
- **Owner policy decisions for John:**
  - `ARCH-01`: Keep embedded `--check` / `*_checks.inc` harnesses in release binaries for extracted-archive verification, or split into a separate `bittitan_checks` target?
  - `ARCH-02`: Retain `pilot_coop.hpp` as an intentional `SessionScheduler` migration target (and fix `COR-04`/`COR-07`), or retire it and retarget `bittitan_coop_acceptance` at `BasinHost`?
  - `RES-04`: Should `flight::dart.ceiling` (`350 m`) stay 100 m below `flight::goliath.ceiling` (`450 m`) and 70 m below Fissure's drones (`420 m`)?
