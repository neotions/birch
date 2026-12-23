# BitTitan & Birch Research Audit

- **Role:** Research reviewer (`@research`)
- **Commit:** `6fc902ca00de65c4846c81405f074c479ebb59ab` (`main`)
- **Scope:** Read-only audit across `docs/research/bittitan/` (`README.md`, `FISSURE.md`, `MP_TURN_RUBBER_BANDING.md`, `mix.cpp`), `games/bittitan/` (`ROUND_CHECKS.md`, `HOSTING.md`, `README.md`, and corresponding C++/Python sources), and `engine/` audio/net headers & implementations.
- **No production code was modified, no commits were created, and `bittitan.exe` GUI was not launched.**

## Evidence Legend

- **Source-verified:** Directly confirmed in the C++20/Python source files at commit `6fc902ca`.
- **Shipped/measured:** Reported from an executed native build, CTest, or offline fixture in the referenced docs (not re-executed during this read-only research pass).
- **Historical doc:** Documented for an earlier version whose code has since moved on.
- **Hypothesis/proposal:** Inferred risk or candidate experiment requiring live/runtime measurement to confirm or falsify.

---

## Findings

### RES-01 — Audio cue bank has only 2 unused slots left (`94 / 96` in `kMaxGameSoundCues`)

- **Priority:** P1
- **Ownership:** Shared (`engine/include/birch/audio.hpp` + `games/bittitan/sound.cpp`)
- **Evidence:**
  - **Source-verified:** `engine/include/birch/audio.hpp#L18` defines `inline constexpr std::size_t kMaxGameSoundCues = 96;`.
  - **Source-verified:** `games/bittitan/sound.cpp#L109-L125` registers `names` ending at `model2097Third` (`94` cues) and enforces `static_assert(names.size() == model2097Third && names.size() <= birch::kMaxGameSoundCues);`.
  - **Source-verified:** `games/bittitan/sound.cpp#L187` also enforces `static_assert(swarm <= birch::kAudioLoopAssets);` where `swarm = 8` and `kAudioLoopAssets = 8` (`8 / 8`, zero headroom for ambient/environmental loops such as Fissure's rescue beacon or shoreline chain).
  - **Source-verified:** `docs/research/bittitan/README.md#L156` (historical 0.5.0 doc) still states *"Birch already supports 32 registered game cues"*, contradicting the current limit of `96`.
- **Observed or potential player impact:**
  - Any new weapon variant, Titan ability, or Fissure landmark cue (more than 2 one-shots or 1 loop) fails compilation unless the engine limits are bumped or cues are consolidated/streamed.
  - Because `AudioMixer` pre-allocates `std::array<GameCueSlot, kMaxGameSoundCues>` and `std::array<AudioLoopAsset, kAudioLoopAssets>` inline in `AudioMixer` (`audio.hpp#L104-L105`), increasing limits increases fixed struct footprint slightly across all worlds (including Dangerous Cavern).
- **Confidence:** High (compile-time `static_assert` limits verified in source).
- **Reproduction / falsification method:**
  - Inspect `names.size()` vs `birch::kMaxGameSoundCues` in `sound.cpp#L125`. Adding a 97th entry to `enum Cue` and `names` fails compilation. Adding a 9th loop fails `sound.cpp#L187`.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* Current caps are `kMaxGameSoundCues = 96` (94 used), `kAudioLoopAssets = 8` (8 used). Options: (a) keep fixed arrays and bump caps to e.g. 128/12; (b) replace fixed arrays with `std::vector` sized at `AudioMixer` construction from the passed `span` (bounded by a high safety ceiling); (c) deduplicate/consolidate unused or near-identical weapon variants in `sound.cpp`.
  2. *Pass 2 (Challenge/counterexample):* Option (a) keeps zero heap allocations in `AudioMixer` constructor and preserves `decoded_bytes()` simplicity, while Option (b) avoids penalizing small worlds (like Dangerous Cavern) with 128 empty `GameCueSlot` structs (`std::vector` header + floats). However, `AudioMixer` already stores decoded PCM on the heap inside each `GameCueSlot::pcm` vector, so `std::array` only saves one outer vector allocation while repeatedly triggering engine-header churn every time BitTitan adds a gun.
  3. *Pass 3 (Recommendation & overturn condition):* Prefer Option (b) (startup-sized `std::vector<GameCueSlot>` and `std::vector<AudioLoopAsset>` with explicit max sanity caps) **or** a conservative bump of `kMaxGameSoundCues` to 128 and `kAudioLoopAssets` to 16 if the engine contract prefers fixed inline tables. *Would overturn:* If profiling or a strict no-outer-vector engine invariant shows `AudioMixer` must avoid changing its container layout, use Option (a) only.
- **Proposed research experiment & acceptance gates:**
  - Run `bittitan.exe --check` and Dangerous Cavern audio checks after measuring `sizeof(AudioMixer)` and `AudioMixer::decoded_bytes()`.
  - Gates: zero clipping/drops/stale events in `Sound::check()`; DC audio unchanged; headroom for ≥30 additional one-shots and ≥4 additional loops without modifying `engine/include/birch/audio.hpp`.

---

### RES-02 — Audio mixer drops excess voices silently with no priority/stealing and hard-clips at `±1.0`

- **Priority:** P1
- **Ownership:** Engine (`engine/src/audio.cpp`) with Game tuning (`games/bittitan/sound.cpp`)
- **Evidence:**
  - **Source-verified:** `engine/include/birch/audio.hpp#L15` sets `kAudioVoices = 32`. `engine/src/audio.cpp#L15` reserves `ambienceVoices = kWorldSoundSources` (`kWorldSoundSources = 12` in `sound_events.hpp#L42`), leaving only **20 one-shot voices** simultaneously active across gunfire, explosions, footsteps, warnings, UI, and hit confirmations.
  - **Source-verified:** `engine/src/audio.cpp#L384-L390` and `L421-L426`: when all one-shot voice slots are occupied, `AudioMixer::play` increments `voiceDrops_` and **returns immediately** without stealing the quietest/oldest voice or reserving dedicated slots for `hitConfirm` / `hitCritical` / `ui` / urgent warnings.
  - **Source-verified:** `engine/src/audio.cpp#L477-L482`: master output sums all voices linearly (`dry` + `world`) and applies hard clamping `std::clamp(..., -1.F, 1.F)` with no soft limiter/compressor, incrementing `clipping_`.
  - **Source-verified:** `games/bittitan/sound.cpp#L569-L574` and `L850-L910` mitigate this in solo/local checks by throttling `rapid` detail/report cues and checking clipping on isolated magazines and a synthetic Goliath+warning+hit mix, **not** a chaotic 24-player Domination teamfight with simultaneous VTOL/Goliath/Sledge/Vector/nuke/incoming fire.
- **Observed or potential player impact:**
  - In dense 12v12 Domination fights, long-tail weapon/thunder/siren/napalm sounds can saturate the one-shot voice pool and silently drop critical **owner hit confirmations**, **shield breaks**, or **incoming missile warnings**.
  - Overlapping high-gain cues (`colossus` at `1.12F`, `thunder` at `1.05F`, `rocket` at `1.08F`, `incoming` at `0.73F`, `hitConfirm` at `0.54F`) at `master = 1.0, effects = 1.0` can sum past `1.0` and hard-clip.
- **Confidence:** High (exact code path verified in `engine/src/audio.cpp`).
- **Reproduction / falsification method:**
  - Write a headless mixer stress test (or extend `mix.cpp`) queueing 32 simultaneous 1.0 s `thunder` / `siren` / `rocket` events, then queueing `SoundCue::hitConfirm` and checking `diagnostics().voiceDrops` and `diagnostics().clipping`.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* Current mixer uses FCFS non-preemptive slot allocation and hard clipping. Options: (a) keep 32 voices and rely on game-side throttling; (b) reserve 4–6 priority voice slots for `dry`/confirmation/UI/critical cues (or steal lowest `targetLeft+targetRight` non-priority voice); (c) increase `kAudioVoices` to 48–64 and add a gentle soft-clip / limiter stage at master output.
  2. *Pass 2 (Challenge/counterexample):* Hard clipping is currently avoided in `Sound::check()` (isolated mags). Counterexample: a Sledge firing (`1.0F`) + simultaneous `thunder` (`1.05F`) + `urgent` (`0.68F`) + `shieldBreak` (`0.85F`) + `hitConfirm` (`0.53F`) at `master = 1.0, effects = 1.0` has theoretical summed peak far above `1.0` before `tanh` sample shaping limits individual WAVs. Even with per-WAV peaks below 0.9, linear addition of 5+ active cues clips.
  3. *Pass 3 (Recommendation & overturn condition):* Add priority-aware voice stealing (protecting `hitConfirm`/`hitCritical`/`ui` and high-gain fresh cues) and evaluate a lightweight soft-limiter at master output (while keeping clipping diagnostics measuring *pre-limiter* overs). *Would overturn:* If a 24-player live combat capture shows peak active one-shots ≤12 and pre-clamp peak ≤0.90 at `master = 1.0, effects = 1.0`.
- **Proposed research experiment & acceptance gates:**
  - Build a synthetic dense-teamfight stress fixture based on `docs/research/bittitan/mix.cpp` (e.g. 24-player rate: 6 simultaneous walkers/pilots, 2 sirens/thunder, 4 incoming, 1 rapid hit-confirm burst, ambient loops).
  - Gates: `0` dropped `hitConfirm`/`hitCritical`/`ui` cues, `0` hard-clipped samples (or controlled transparent soft-limiting with measured THD), callback p99 render time well below 16.67 ms (target `< 2 ms`).

---

### RES-03 — `docs/research/bittitan/MP_TURN_RUBBER_BANDING.md` is stale: both the `resolvedSequence` ACK fix and pitch-limit clamping have already landed in `basin.cpp`

- **Priority:** P1 (Doc/Verification Drift)
- **Ownership:** Shared (`docs/research/bittitan/MP_TURN_RUBBER_BANDING.md` + `games/bittitan/basin.cpp`)
- **Evidence:**
  - **Historical doc:** `docs/research/bittitan/MP_TURN_RUBBER_BANDING.md#L3` states: *"Confirmed in the native code at `81cd1f0` (BitTitan 0.10.3). Fix proposed, game unchanged."* It lists three open items: (1) separate `resolvedSequence` from `receivedSequence`; (2) publish regular snapshots on simulated ticks instead of `!publish_`; (3) preserve ordered pitch clamps on the host; plus (4) unsent pilot look preview in `Game::camera`.
  - **Source-verified (fixed):**
    - `games/bittitan/basin.hpp#L82` tracks separate `receivedSequence` and `resolvedSequence` per `Session`.
    - `games/bittitan/basin.cpp#L835-L840` (`BasinHost::step_game()`) advances `session.resolvedSequence = session.receivedSequence;` **only** after `game_.step_basin()` completes.
    - `games/bittitan/basin.cpp#L1023` serializes `own.word(session.resolvedSequence);` instead of `receivedSequence`.
    - `games/bittitan/basin.cpp#L846` derives snapshot publication from `const bool simulate = scheduler_.host_tick() % simulationDivisor == 0;` and passes `simulate, true` (replacing `!publish_`).
    - `games/bittitan/basin.cpp#L810-L815` explicitly clamps each ground `pitchDelta` against `flight::look_pitch` / `flight::ground_pitch` to match client clamping.
    - `games/bittitan/game.cpp#L758-L761` previews unsent look input for **both** `basin()` and `is_aircraft(player_.chassis)` (`if ((basin() || is_aircraft(player_.chassis)) && ...)`).
  - **Remaining nuance (source-verified):** In `games/bittitan/basin.cpp#L742-L751`, during `!match.live()` (lobby/intermission/results), `BasinHost::input()` updates `session.receivedSequence = seq;` and discards gameplay deltas, and `BasinHost::pump()` (`L890-L893`) calls `step_game()` only when `lobby_.start` is set (else `++game_.tick_`). This is safe during lobby/intermission because the client also clears gameplay input when `!view.match().live()` (`basin.cpp#L1275-L1281`). However, `MP_TURN_RUBBER_BANDING.md` still advertises the bug as "unfixed" and cites line numbers from `0.10.3`.
- **Observed or potential player impact:**
  - Engineers or agents consulting `MP_TURN_RUBBER_BANDING.md` may waste effort re-fixing resolved bugs or misdiagnose future camera/network stutters.
  - Meanwhile, the **pacing / frame-time alternation** observation in `MP_TURN_RUBBER_BANDING.md#L33-L41` (alternating 29.01 ms / 4.32 ms loop intervals) has **no documented follow-up measurement** confirming whether display/frame pacing was resolved.
- **Confidence:** High (all four code paths verified directly in `basin.hpp`, `basin.cpp`, `game.cpp`).
- **Reproduction / falsification method:**
  - Run `build/windows-release/Release/bittitan_host.exe --turn-check` (not executed in this read-only audit) to verify the implemented `resolvedSequence` regression check.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* All 3 proposed fixes + pilot look preview are present in `6fc902ca`. Options: (a) leave doc as historical artifact with no banner; (b) add a clear status header marking the `0.10.3` findings as resolved in source and pointing to `--turn-check`, while keeping the unresolved pacing observation open.
  2. *Pass 2 (Challenge/counterexample):* Is there any remaining edge case in `resolvedSequence`? In `BasinHost::input()` (`basin.cpp#L728-L785`), when `controlled != slot.entity` or `targeting != slot.player.targeting`, `receivedSequence` advances and input is dropped, which is fine *if* the next `step_game()` clears or doesn't re-apply stale input. On `controller()` generation change (`basin.cpp#L676-L693`), both sequences reset to `0`. Still, `MP_TURN_RUBBER_BANDING.md#L64` noted live TCP verification and two-machine play were *not run* when written.
  3. *Pass 3 (Recommendation & overturn condition):* Update `MP_TURN_RUBBER_BANDING.md` header status (clearly separating historical `0.10.3` evidence from current `0.20.3` code) and explicitly track live TCP pacing/alternation as the remaining open question. *Would overturn:* If `--turn-check` fails or a live TCP capture reproduces mid-turn rollbacks.
- **Proposed research experiment & acceptance gates:**
  - Execute `bittitan_host.exe --turn-check` and capture a live TCP frame/input trace (with raw input, `receivedSequence`, `resolvedSequence`, swapchain wait, limiter sleep).
  - Gates: `--turn-check` passes with 0 reversals; live gameplay p99 frame interval ≤18 ms at 60 Hz cap without alternating 29 ms / 4 ms cadence.

---

### RES-04 — `FISSURE.md` design proposal diverges sharply from shipped `fissure.hpp` geometry, height, and ceiling

- **Priority:** P2 (Doc / Design Contract Drift)
- **Ownership:** Game (`docs/research/bittitan/FISSURE.md` vs `games/bittitan/fissure.hpp`)
- **Evidence:**
  - **Historical/proposal doc:** `docs/research/bittitan/FISSURE.md` describes a **+8 m to +808 m** fjord (800 m vertical drop), `midY = 408`, `crownY = 808`, `shipY = 208`, `fallsY = 608`, `fighterCeiling = 980 m`, `orbitCenter = (0, 0, +380)`, and objectives at `x = ±212`.
  - **Source-verified (shipped `fissure.hpp`):** `games/bittitan/fissure.hpp#L10-L33` implements a **compressed 216 m drop**:
    - `dockY = 4`, `shipY = 58`, `undertrussY = 102`, `midY = 112`, `fallsY = 166`, `crownY = 220`.
    - `fighterCeiling = 420.F` (not 980 m; `flight::goliath.ceiling = 450` in `harbor_flight.hpp#L15` is **higher** than `fissure::fighterCeiling`!).
    - `orbitCenter = {0.F, 0.F, 120.F}` (not `{0, 0, 380}`).
    - Objectives at `A: (-188, 112, 0)`, `B: (0, 220, -82)`, `C: (0, 112, 0)`, `D: (0, 4, 76)`, `E: (188, 112, 0)`.
    - `groundMaxZ = 216`, `flightMaxZ = 440` (vs proposal's channel out to `z = +660`).
  - **Source-verified:** `games/bittitan/README.md#L76` correctly reflects the shipped `216 m` drop.
- **Observed or potential player impact:**
  - Note also that in `games/bittitan/harbor_flight.hpp#L14-L15`, `flight::dart.ceiling` uses `bittitan::fighterCeiling` (`350.F` in `games/bittitan/game.hpp#L3`), **not** `fissure::fighterCeiling` (`420.F` in `fissure.hpp#L12`). Meanwhile `flight::goliath.ceiling = 450.F` stays hardcoded. That creates a **100 m gap** between `dart.ceiling` (350 m) and `goliath.ceiling` (450 m), and a **30 m gap** between Fissure drones (`420 m` in `air_npcs.inc#L162`) and Goliath (`450 m`).
- **Confidence:** High (exact constants verified across `game.hpp`, `fissure.hpp`, `harbor_flight.hpp`, `air_npcs.inc`).
- **Reproduction / falsification method:**
  - Compare `bittitan::fighterCeiling` (`350.F`) and `fissure::fighterCeiling` (`420.F`) against `flight::goliath.ceiling` (`450.F`) and `air_npcs.inc#L162` (`d.locust() ? 160.F : fissure::fighterCeiling`).
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* `FISSURE.md` is labeled "Design proposal" and has not been cross-referenced to the shipped 216 m compressed layout. Options: (a) leave `FISSURE.md` with a note pointing to the shipped `fissure.hpp` scale; (b) rewrite `FISSURE.md` to match `fissure.hpp`.
  2. *Pass 2 (Challenge/counterexample):* Does the 350 m / 420 m / 450 m ceiling mismatch cause an actual gameplay issue? Yes potentially: Goliath can cruise at 420–450 m above both Dart (`350 m` default ceiling) and Hornets (`420 m` ceiling on Fissure), unless map-specific flight clamping in `game.cpp` overrides `dart.ceiling` / `goliath.ceiling`.
  3. *Pass 3 (Recommendation & overturn condition):* Add a concise "Shipped implementation note" at the top of `FISSURE.md` summarizing the 216 m scale in `fissure.hpp`, and inspect/confirm whether Goliath's ceiling should remain higher than Dart's on Fissure. *Would overturn:* If Goliath flight physics in `game.cpp` already clamp to `fissure::fighterCeiling` or if intentional high-altitude sanctuary is desired.
- **Proposed research experiment & acceptance gates:**
  - Extend `fissure_checks.inc` (or `bittitan_airspace_tests`) to test Dart vs Goliath max-altitude engagement on Fissure.
  - Gates: Both aircraft respect intended map ceiling; no out-of-bounds or `compact()` clamping (`±1024 m` check).

---

### RES-05 — Overhead strikes and Titan drops use hardcoded vertical probe bounds (`y = 550`, `-450` depth)

- **Priority:** P2
- **Ownership:** Game (`games/bittitan/titan_abilities.inc`, `games/bittitan/domination.inc`)
- **Evidence:**
  - **Source-verified:** `games/bittitan/titan_abilities.inc#L129` starts overhead strike raycasts at a hardcoded altitude:
    `const auto hit = arena_->physics().raycast({x, 550, z}, {0, -600, 0});`
  - **Source-verified:** `games/bittitan/domination.inc#L370` probes Titan drop sites with a fixed `-450` vertical ray length:
    `auto ground = arena_->physics().raycast({at.x, probeTop, at.z}, {0, -450, 0});`
  - **Why this matters:** It currently works on Downtown (`+200 m`), New Eden, Cinder Basin (`+152 m`), and shipped Fissure (`crownY = 220 m`), **but** would silently miss roofs/terrain if a future map exceeds `550 m` elevation or has a drop probe depth exceeding `450 m` (such as the originally proposed 808 m Fissure).
- **Observed or potential player impact:**
  - Currently latent on shipped maps; breaks silently on tall future vertical maps (strikes passing under/missing high geometry or invalid drop placements).
- **Confidence:** High (source lines verified).
- **Reproduction / falsification method:**
  - Inspect `titan_abilities.inc#L129` and `domination.inc#L370`. Any test placing a roof above `y = 550` or drop delta `> 450` triggers a miss.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* Hardcoded `550` / `-600` / `-450` literals. Options: (a) keep literals while maps stay `< 250 m`; (b) derive probe tops/lengths from map-owned metadata on `Arena` (e.g. `sky_probe_y()` / `drop_probe_depth()`).
  2. *Pass 2 (Challenge/counterexample):* Counterexample: Fissure `crownY` is `220 m`, so `550` is 330 m above Crown today—zero immediate failure.
  3. *Pass 3 (Recommendation & overturn condition):* Low-urgency cleanup: replace literals with `Arena` constants only when adding a taller map or touching strike/drop validation. *Would overturn:* If any shipped map geometry (e.g. Downtown HQ helipad or Fissure dish) exceeds `y = 550` or `probeTop - y > 450`.
- **Proposed research experiment & acceptance gates:**
  - Audit max world `y` across all shipped map layouts in `Arena` and assert `maxY < strikeProbeY` at build or test time.
  - Gate: `0` strike or drop raycasts starting inside or below playable geometry.

---

### RES-06 — `basin.cpp` snapshot budget relies on dynamic cosmetic trimming (`trim_pairs`) under full 24-player + drone load

- **Priority:** P1 (Scaling / Parity Risk)
- **Ownership:** Game (`games/bittitan/basin.cpp`, `games/bittitan/domination_wire.inc`)
- **Evidence:**
  - **Source-verified:** `games/bittitan/basin.cpp#L29-L55` defines hard `4096`-byte limits for **both** `publicPayload` and `privatePayload`.
  - **Source-verified:** `games/bittitan/basin.cpp#L973` overflows whole drone records from `pub` into `own` once `pub.bytes.size() + droneBytes > publicBudget`.
  - **Source-verified:** `games/bittitan/basin.cpp#L49-L54` computes `trim_pairs(fields, overflow)` to dynamically shrink `maxTracers` (32) and `maxBursts` (24) so the worst-case private snapshot stays within `4096` bytes.
  - **Source-verified:** `games/bittitan/basin.cpp#L1150-L1151` executes `Reader::require(pub.bytes.size() <= (dom ? payloadLimit : publicBudget) && own.bytes.size() <= payloadLimit);`, which throws/rejects the snapshot if either exceeds 4096 bytes.
  - **Shipped/measured (per `games/bittitan/ROUND_CHECKS.md#L19`):** With 24 long names in `0.17.0`, the **largest measured live update was `4,041` public bytes**—leaving only **55 bytes of headroom** in the 4,096-byte public packet! (Since `0.17.0`, Quasar/Ion and additional maps/fields were added, though `protections()` reuses a single word.)
- **Observed or potential player impact:**
  - In heavy 24-player Domination fights with many active drones, field effects (nukes, mortar barrages, smokes, napalm), and long player names, `pub` approaches saturation (55 bytes headroom measured in `0.17.0`), pushing drone records into `own` and aggressively trimming visible tracers and explosion bursts.
  - Adding even small new per-player replicated state (e.g., 3 bytes/player × 24 = 72 bytes) risks overflowing `publicBudget` and crashing/disconnecting the snapshot serializer.
- **Confidence:** High (budget math verified in `basin.cpp`, `4,041 / 4,096` measured in `ROUND_CHECKS.md`).
- **Reproduction / falsification method:**
  - Run `bittitan_host.exe --domination-check` and `bittitan_airspace_tests.exe` while printing max `publicPayload.size()` and `privatePayload.size()` and max `trim_pairs` value across all 24 seats with max-length names, all drones alive, max `FieldEffect::capacity`, and active transports.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* Current hard ceiling is `4096 + 4096 = 8192` bytes per snapshot with overflow spilling from public to private. Options: (a) keep 4096/4096 and compress more fields; (b) raise `payloadLimit` in `engine/include/birch/net_*` and `basin.cpp` (e.g. 6144 or 8192) as a coordinated protocol bump; (c) delta-compress unchanged defenders/drones/player poses.
  2. *Pass 2 (Challenge/counterexample):* Option (b) is cheap for modern broadband/LAN, **but** at 24 clients × 60 Hz, doubling `publicPayload` from 4 KB to 8 KB raises peak host egress from ~5.9 MB/s (47 Mbps) to ~11.8 MB/s (94 Mbps), which matters for residential upload links (`HOSTING.md` notes a home PC host on `TCP 38121`).
  3. *Pass 3 (Recommendation & overturn condition):* Prefer Option (c) (delta or lower-rate replication for static/distant drones and defenders, keeping full 60 Hz for local/combat actors) **before** raising the 4,096-byte packet ceiling. *Would overturn:* If current `0.20.3` worst-case public+private measurement already shows substantial headroom (`> 512 bytes` unused in both) or if home-host bandwidth is never constrained.
- **Proposed research experiment & acceptance gates:**
  - Instrument `snapshot_checks.inc` / `--domination-check` on `0.20.3` to report p50/p95/max `publicPayload`, `privatePayload`, `droneOverflow`, and `trim_pairs` across all maps (Downtown, New Eden, Cinder Basin, Fissure, Heavenfall).
  - Gates: ≥256 bytes worst-case headroom on both `pub` and `own` with 24 max-length names, max drones, and max fields; host egress ≤6 MB/s at 24 clients × 60 Hz.

---

### RES-07 — Compact coordinate encoding (`1/32 m` int16) silently clamps positions outside `[-1024, +1023.96875] m`

- **Priority:** P2
- **Ownership:** Game (`games/bittitan/basin.cpp`)
- **Evidence:**
  - **Source-verified:** `games/bittitan/basin.cpp#L110-L116`:
    `std::clamp(f * 32.F, -32768.F, 32767.F)` encodes world positions and velocities into signed 16-bit fixed-point (`[-1024.0, +1023.96875]`).
  - **Source-verified:** `basin.cpp#L55` asserts `Arena::extent < 1023.F` (which only checks the Harbor `extent = 682.67 m`), **not** per-map `flightMaxZ`, `fighterCeiling`, `eden` bounds, `fissure` bounds, or `heavenfall` bounds.
  - **Source-verified:** Shipped maps fit comfortably today (`fissure`: `|x|<=340, z in [-210, 440], y<=450`), so no live overflow occurs on shipped geometry.
- **Observed or potential player impact:**
  - No player impact on current maps; silent position pinning/client-host desync if an eject, projectile, or future map exceeds `±1024 m` on any axis (e.g., an enlarged fjord or high-speed velocity vector `> 1023 m/s`).
- **Confidence:** High (exact clamp and `static_assert` scope verified in `basin.cpp`).
- **Reproduction / falsification method:**
  - Add a `static_assert` checking all map bounds (`fissure::flightHalfX`, `fissure::flightMaxZ`, `fissure::fighterCeiling`, `Arena::downtownExtent`, `Arena::rangeExtent`, `orbital::halfLength`) against `1023.F`.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* `compact()` clamps silently to `±1024`. Options: (a) keep `int16` 1/32 m and assert all map bounds; (b) widen to `1/16 m` (`±2048 m`) or map-relative origin/scale.
  2. *Pass 2 (Challenge/counterexample):* Counterexample: `1/16 m` halves spatial precision (6.25 cm steps), which may introduce visible micro-jitter on slow footsteps or tight grapple anchors.
  3. *Pass 3 (Recommendation & overturn condition):* Keep `1/32 m` for current maps and add compile-time `static_assert` guards for **all** maps plus `maxProjectileSpeed < 1023`. *Would overturn:* If a new map genuinely needs `> 1024 m` reach (then use per-map center offset before quantization).
- **Proposed research experiment & acceptance gates:**
  - Compile-time bounds check covering all 5 map namespaces.
  - Gate: `0` unguarded map constants or projectile speeds that could clamp in `compact()`.

---

### RES-08 — Multiple stale version/content claims across BitTitan docs

- **Priority:** P3 (Documentation Hygiene)
- **Ownership:** Game (`docs/research/bittitan/`, `games/bittitan/`)
- **Evidence:**
  - **Source-verified vs Docs:**
    1. `docs/research/bittitan/README.md#L156` (0.5.0 section): states *"Birch already supports 32 registered game cues"* (actual: `kMaxGameSoundCues = 96` in `engine/include/birch/audio.hpp#L18`).
    2. `docs/research/bittitan/MP_TURN_RUBBER_BANDING.md#L3`: states *"Fix proposed, game unchanged"* at `0.10.3` (actual: implemented in `basin.hpp`/`basin.cpp` — see `RES-03`).
    3. `docs/research/bittitan/FISSURE.md`: shows proposed 800 m fjord / 980 m ceiling without a pointer to shipped 216 m / 420 m `fissure.hpp` (see `RES-04`).
    4. `games/bittitan/ROUND_CHECKS.md`: documents `0.17.0` verification while `games/bittitan/HOSTING.md` and `games/bittitan/README.md` are at `0.20.3` (expected as a dated verification record, though a quick reader could mistake it for the latest release's checks).
- **Observed or potential player impact:**
  - No direct player impact; wastes developer/agent research time and obscures which checks have been run on `0.20.3`.
- **Confidence:** High (direct text comparison against source).
- **Reproduction / falsification method:**
  - Compare the cited lines in each doc against `engine/include/birch/audio.hpp#L18`, `games/bittitan/basin.cpp#L835-L846`, and `games/bittitan/fissure.hpp#L10-L33`.
- **Three-pass research summary:**
  1. *Pass 1 (Baseline & options):* Docs evolved across 0.5.0 → 0.10.3 → 0.17.0 → 0.20.3 without archiving old claims. Options: (a) rewrite historical sections; (b) add brief status banners at the top of historical research docs pointing to current source truth.
  2. *Pass 2 (Challenge/counterexample):* Rewriting historical sections destroys useful provenance of earlier decisions and measurements.
  3. *Pass 3 (Recommendation & overturn condition):* Keep dated historical evidence intact, add concise 1–2 line status headers marking superseded claims and linking to current code.
- **Proposed research experiment & acceptance gates:**
  - Documentation link/fact check during release prep.
  - Gate: No active/unmarked research doc contradicts current `static_assert` limits or claims a shipped fix is unimplemented.

---

## Areas Checked with No Defect Found

- **MP turn acknowledgment & publish cadence (`games/bittitan/basin.cpp#L835-L846`, `L1023`):** Verified `resolvedSequence` is cleanly separated from `receivedSequence`, reset on control generation change (`basin.cpp#L676-L693`), and only advanced after `game_.step_basin()`. Regular snapshots derive from `scheduler_.host_tick() % simulationDivisor == 0`.
- **Ground pitch clamping parity (`games/bittitan/basin.cpp#L810-L815`):** Verified host applies per-input `flight::ground_pitch` clamping matching client prediction.
- **Pilot unsent look preview (`games/bittitan/game.cpp#L758-L761`):** Verified `Game::camera()` previews unsent look deltas for both `basin()` and `is_aircraft(player_.chassis)`.
- **Fissure & Heavenfall multi-level map definitions (`games/bittitan/fissure.hpp`, `games/bittitan/heavenfall.hpp`):** Verified explicit, self-contained coordinate namespaces and dedicated test suites (`fissure_checks.inc`, `heavenfall_checks.inc`).

---

## Unresolved Questions

1. **Frame/loop pacing alternation (`MP_TURN_RUBBER_BANDING.md#L33-L41`):** Has the alternating ~29 ms / ~4 ms loop interval observed in the earlier flight CSV been re-measured on `0.20.3`? No post-fix pacing trace was found in the inspected docs.
2. **`0.20.3` worst-case snapshot byte headroom:** `ROUND_CHECKS.md` measured `4,041 / 4,096` public bytes on `0.17.0`. Current `0.20.3` worst-case byte sizes (with Quasar/Ion, Fissure, Heavenfall, and max-length names) were not executed or recorded here.
3. **Dense 24-player audio mix behavior:** `Sound::check()` verifies isolated magazines, footsteps, and one Goliath+warning+hit loop. It remains untested whether a chaotic 12v12 firefight causes voice drops on `hitConfirm`/`ui`/`urgent` or clips past `1.0` at max volume.
4. **Live two-machine TCP & listening tests:** Per repo docs, blind A/B/C/D listening preference (`docs/research/bittitan/README.md`) and live multi-PC TCP play on `0.20.3` remain unverified by automated checks.
