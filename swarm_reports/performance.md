# BitTitan & Birch Performance Review

- **Branch / Commit:** `main` @ `6fc902ca00de65c4846c81405f074c479ebb59ab`
- **Reviewer:** `@performance`
- **Methodology & Limitations:** Static source audit against `docs/ENGINEERING_STANDARDS.md`. No production code was modified, no game window was launched, and **no GPU or live interactive frame-time measurements were collected**. Every finding below clearly separates **source-inferred static risk** from **measured runtime cost**. CPU submission timing is never conflated with GPU execution time.

---

## Findings Summary

| ID | Priority | Ownership | Confidence | Area |
| --- | --- | --- | --- | --- |
| PERF-01 | P1 | Shared (Engine / Game) | High | Multiple redundant full/half/quarter-screen blur filter chains per frame |
| PERF-02 | P1 | Game | High | Static tripwire pylons recomputed via 4 physics queries per tripwire per tick and per frame |
| PERF-03 | P2 | Game | High | O(N²) hidden-face culling and inner-loop `std::vector` heap churn in `emit_surfaces()` |
| PERF-04 | P2 | Game | High | Per-frame Jolt `raycast()` calls in HUD/radar visibility loops |
| PERF-05 | P2 | Game | Medium | Synchronous worst-case 48-iteration route search with motor teleports on 60 Hz sim tick |
| PERF-06 | P2 | Game | Medium | Unreserved per-frame `DrawList` rebuild inside `cockpit()` |
| PERF-07 | P3 | Game | High | `draw_game()` builds UI/HUD geometry immediately discarded by `ui.clear_geometry()` |
| PERF-08 | P3 | Game | High | Synchronous startup synthesis of ~9.2 MB loop PCM and ~94 sequential WAV loads |

---

## Detailed Findings

### PERF-01 — Redundant Multi-Pass Blur Filter Chains per Frame
- **Priority:** P1
- **Ownership:** Shared (`birch_render` + `bittitan`)
- **Confidence:** High (static path verified; GPU frame cost **not measured**)
- **Location:**
  - `engine/src/render.cpp:964-1025` (`Impl::filter_pass`, `Impl::run_filter`)
  - `engine/src/render.cpp:1915-1960` (`Renderer::draw`)
  - `games/bittitan/visuals.cpp:3995, 4027, 4057` (`bloom` enabled in Heavenfall, Fissure, Gauntlet)
  - `games/bittitan/domination_hud.inc:292, 341, 417, 456` / `games/bittitan/visuals.cpp:3120` (`glass_card` / `hud_card` emitting `ui.blurRegions`)
- **Evidence:**
  ```cpp
  // engine/src/render.cpp:1915-1960
  if (profile.bloom > 0.F) {
      i.run_filter(cmd, true);
      i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->bloom.get(),
                    {3, profile.bloom, 0, 0}, true);
  }
  if (profile.softBlend > 0.F || profile.distanceBlur > 0.F) {
      i.run_filter(cmd, false);
      ...
  }
  ...
  if (blurUi) {
      i.run_filter(cmd, false);
      i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->soft.get(),
                    {2, 1, 0, 0}, true, nullptr, nullptr, ui.blurRegions);
  }
  ```
  Each call to `run_filter()` executes **3 separate render passes** (color → half, half → quarter, quarter → half), followed by a composite render pass (**4 render passes per effect**). Inside the UI blur composite pass (`render.cpp:989-1011`), each `BlurRegion` triggers **3 scissored fullscreen-triangle draws**.
- **Player Impact (Source-Inferred):** On maps with `bloom > 0` and `glass_card` UI blur active (Heavenfall, Fissure, Gauntlet), every frame executes **8 extra render passes** (two full downsample-blur chains plus composites). If `softBlend` or `distanceBlur` are also enabled via GraphicsLab, this grows to **12 extra render passes** per frame, plus `3 × ui.blurRegions.size()` fullscreen-triangle draws. On high-resolution displays or integrated GPUs, this is a significant potential fill-rate / render-pass-overhead bottleneck.
- **Benchmark / Reproduction:** Capture GPU pass timestamps (e.g., RenderDoc or Vulkan timestamp queries) on a 1920×1080 or 2560×1440 frame in Fissure and Gauntlet with `bloom` and HUD `glass_card` active vs. `blurRegions` disabled.
- **Proposed Fix / Experiment:**
  1. Reuse the `filters->half` blurred result across `softBlend`/`distanceBlur` and `blurUi` when both run on the same scene color (saves 3 render passes when both are enabled).
  2. Skip `run_filter` for `blurUi` when no `ui.blurRegions` are valid/visible, or gate UI backdrop blur behind a quality setting in `GraphicsProfile`.
  3. Consider drawing a tight quad covering each blur region band instead of a fullscreen triangle with scissor.

---

### PERF-02 — Static Tripwire Pylons Recomputed via Physics Queries Every Tick and Every Frame
- **Priority:** P1
- **Ownership:** Game (`bittitan`)
- **Confidence:** High (static path verified; CPU cost **not measured**)
- **Location:**
  - `games/bittitan/titan_fields.inc:81-97` (`Game::tripwire_pylons`)
  - `games/bittitan/titan_fields.inc:335` (`Game::update_fields`)
  - `games/bittitan/titan_effects.inc:478` (`world_fields` render path)
- **Evidence:**
  ```cpp
  // titan_fields.inc:81-97
  std::array<Vec3, 3> Game::tripwire_pylons(const FieldEffect &e) const {
      ...
      for (int i : {0, 2}) {
          const Vec3 clamped = arena_->physics().camera_sweep(probeStart, desired, .22F);
          if (const auto hit = arena_->physics().raycast(raised(clamped, 1.8F), {0, -5.5F, 0});
              hit && hit->normal.y >= .55F)
              pylons[i] = raised(hit->position, .12F);
          else
              pylons[i] = {clamped.x, e.point.y, clamped.z};
      }
      return pylons;
  }
  ```
  `tripwire_pylons()` depends only on `e.point`, `e.seed`, and static world geometry — none of which change after `drop_tripwire()` places the field. Yet it is called **every 60 Hz simulation tick** (`titan_fields.inc:335`) AND **every rendered frame** (`titan_effects.inc:478`).
- **Player Impact (Source-Inferred):** Each active tripwire performs **2 `camera_sweep` + 2 `raycast` calls per tick** on both server and client, plus **another 2 `camera_sweep` + 2 `raycast` calls per rendered frame** on the client. With up to 24 players placing one tripwire each, that is up to 96 redundant physics queries per 60 Hz tick on the host (5,760 queries/sec) and additional redundant queries every frame on clients.
- **Benchmark / Reproduction:** Profile `BasinHost::pump()` with 24 active tripwires placed (measure `p95TickMicros` / `p99TickMicros` from `host.metrics()`) before and after caching.
- **Proposed Fix:** Compute the 3 pylon positions once when creating the `FieldKind::tripwire` (or lazily cache on `FieldEffect` if reconstructed from a snapshot) and reuse them in both `update_fields()` and `world_fields()`.

---

### PERF-03 — O(N²) Hidden-Face Removal and Inner-Loop Allocations in `emit_surfaces()`
- **Priority:** P2
- **Ownership:** Game (`bittitan`)
- **Confidence:** High (static complexity verified; map-load timing **not measured**)
- **Location:**
  - `games/bittitan/surface_mesh.hpp:41-147` (`emit_surfaces`)
  - Callers: `games/bittitan/arena.cpp:742, 783, 796, 831, 838, 869`
- **Evidence:**
  ```cpp
  // surface_mesh.hpp:45-62
  for (size_t i = 0; i < boxes.size(); ++i) {
      ...
      for (int axis = 0; axis < 3; ++axis)
          for (int sign : {-1, 1}) {
              ...
              for (size_t j = 0; j < boxes.size() && !pieces.empty(); ++j) { ... }
  ```
  ```cpp
  // surface_mesh.hpp:107-111 (when fine == true)
  for (float y = ...; y < face.t - .0001F; y += along)
      for (float x = ...; x < face.r - .0001F; x += across) {
          ...
          std::vector<FaceRect> remaining{cell};
  ```
- **Player Impact (Source-Inferred):** Map construction time scales quadratically with the number of `SurfaceBox` entries in a batch. When `fine == true` (`title`, `fixture`, `training`, `range`), every 4.5×3.3 m / 3.8×5.9 m face cell also triggers a heap allocation for `std::vector<FaceRect> remaining`. (`build_mountain` passes `fine = false` and clears `yard.surfaces` per tile, which limits its exposure.)
- **Benchmark / Reproduction:** Time `Arena(Arena::Layout::training)` and `Arena(Arena::Layout::range)` construction and measure heap allocations with a counting allocator or Tracy/ETW.
- **Proposed Fix:**
  1. Hoist `std::vector<FaceRect> remaining;` outside the `(y, x)` cell loops and use `remaining.assign(1, cell);`.
  2. If any `emit_surfaces()` batch grows large, add a simple spatial grid or sorted sweep along `axis` to prune non-overlapping `boxes[j]`.

---

### PERF-04 — Per-Frame Jolt Raycasts Inside HUD / Radar Rendering
- **Priority:** P2
- **Ownership:** Game (`bittitan`)
- **Confidence:** High (static path verified; frame cost **not measured**)
- **Location:**
  - `games/bittitan/visuals.cpp:3096` (`combat_bars` lambda inside `hud()`)
  - `games/bittitan/visuals.cpp:3231` (`hud()` loop over `g.allies()`)
- **Evidence:**
  ```cpp
  // visuals.cpp:3223-3231
  for (const auto &[id, other] : g.allies()) {
      ...
      const bool checkCover = g.domination() || other.chassis != Chassis::pilot ||
                              is_aircraft(p.chassis) || other.markedTicks;
      const bool visible =
          !other.cloakTicks && !hiddenInfantry &&
          (!checkCover || !g.mission().physics().raycast(view.eye, body - view.eye));
  ```
  Additionally, `combat_bars()` (`visuals.cpp:3096`) performs another `raycast(view.eye, body - view.eye)` for actors inside the aim radius or wounded within 70 m (even after `visuals.cpp:3231` already checked LOS for `other`).
- **Player Impact (Source-Inferred):** On a full 24-player Domination match (plus parked walkers and grunts in `g.allies()`), every rendered frame executes dozens of Jolt raycasts solely for radar and health-bar visibility. Because this runs inside the render loop rather than the 60 Hz sim tick, CPU cost scales with render frame rate.
- **Benchmark / Reproduction:** Measure `hud()` time in a 24-player Domination replay/fixture at high FPS (e.g., 144 Hz+) on Downtown or New Eden, counting raycasts per frame.
- **Proposed Fix:**
  1. Reuse the boolean `visible` LOS result from line 3231 when calling `combat_bars()` so the same actor is never raycast twice per frame.
  2. Skip the radar LOS raycast for actors outside radar range or far behind cover when not needed, or cache per-actor LOS results updated at a lower cadence (e.g., 15–20 Hz) keyed by actor ID + generation.

---

### PERF-05 — Synchronous 48-Iteration Transport Route Search on 60 Hz Tick
- **Priority:** P2
- **Ownership:** Game (`bittitan`)
- **Confidence:** Medium (static worst-case verified; depends on map congestion / retry frequency)
- **Location:** `games/bittitan/transports.inc:3-81` (`Game::transport_route`), called from `transports.inc:179` (`Game::step_transports`)
- **Evidence:**
  On an inactive transport ready to launch, `transport_route()` constructs a temporary `birch::CharacterMotor` and runs up to 48 candidate sites (`for (int i = 0; i < 48; ++i)`). For a troop transport (`!t.carrier`), each candidate performs up to 2 vertical `raycast`s, 2 vertical `sweep_sphere`s, and 2 `CharacterMotor::teleport()` calls, followed by 2 corridor `sweep_sphere`s. If no flag site succeeds, it retries with `base` (`try_site(base)`), potentially doubling the iterations in a single 60 Hz tick. Failure backs off via `t.available = tick_ + 60`.
- **Player Impact (Source-Inferred):** Can cause transient server/solo tick-time spikes when a transport repeatedly searches for a valid landing zone in obstructed terrain.
- **Benchmark / Reproduction:** Instrument `Game::transport_route()` duration in `--transport-check` and during a busy Downtown/Fissure match.
- **Proposed Fix:** Precompute or cache validated transport landing pads per flag/base at arena load (or amortize candidate checks across multiple ticks instead of scanning all 48+ sites synchronously).

---

### PERF-06 — Unreserved Per-Frame `DrawList` Allocation and Rebuild in `cockpit()`
- **Priority:** P2
- **Ownership:** Game (`bittitan`)
- **Confidence:** Medium (static path verified; exact vertex count/bytes **not measured**)
- **Location:** `games/bittitan/visuals.cpp:1778-1788` (`cockpit`)
- **Evidence:**
  ```cpp
  void cockpit(DrawList &foreground, const Game &game, ...) {
      ...
      DrawList model;
  ```
  Unlike `portrait()` (`visuals.cpp:1395-1416`) and `draw_loadout_item()` (`visuals.cpp:3651-3702`), which cache their geometry in `static` storage, `cockpit()` creates a fresh local `DrawList model;` with no `reserve()` call on every frame and populates it with all weapon/cockpit geometry before transforming and pushing it into `foreground`.
- **Player Impact (Source-Inferred):** Causes multiple small-to-medium `std::vector<DrawVertex>` reallocations per frame during active first-person play.
- **Benchmark / Reproduction:** Count allocations and `model.vertices.capacity()` inside `cockpit()` for each chassis and pilot weapon.
- **Proposed Fix:** Reuse a `thread_local DrawList model;` with `.clear_geometry()` at entry (retaining capacity across frames without heap churn).

---

### PERF-07 — `draw_game()` Builds UI Geometry Immediately Cleared in `play.cpp`
- **Priority:** P3
- **Ownership:** Game (`bittitan`)
- **Confidence:** High (static path verified)
- **Location:** `games/bittitan/play.cpp:571-583`
- **Evidence:**
  ```cpp
  casters = draw_game(game, camera, scene, translucent, ui, foreground, ...);
  if (game.domination() && game.match().opening()) {
      ui.clear_geometry();
      ...
  }
  if (controls.menu.panel() && !prompts.calling && !spawning) {
      ui.clear_geometry();
      controls.menu.draw(ui, renderer, prefs.current, game, prompts);
  }
  ```
- **Player Impact (Source-Inferred):** While paused with a menu panel open or during the Domination opening flyover, `draw_game()` still builds the full HUD (including any PERF-04 raycasts, string formatting, and `blurRegions` pushbacks — note `clear_geometry()` clears `vertices`, `blurRegions`, etc.), only for `play.cpp` to discard it immediately afterward.
- **Proposed Fix:** Pass a `bool drawHud` flag into `draw_game()` and skip the HUD layout block (`visuals.cpp:4435-4470`) when `drawHud` is false.

---

### PERF-08 — Synchronous Startup Audio Synthesis and Sequential WAV Loading
- **Priority:** P3
- **Ownership:** Game (`bittitan`)
- **Confidence:** High (static path verified; startup latency **not measured**)
- **Location:** `games/bittitan/sound.cpp:188-256` (`ambience`), `games/bittitan/sound.cpp:307-313` (`Sound::Sound`)
- **Evidence:**
  `Sound::Sound()` calls `ambience()`, which synchronously synthesizes 8 looping tracks × 6 s × 48 kHz = 2,304,000 `float` samples (~9.2 MB) with `std::sin()` calls on the main thread, and passes 94 WAV asset paths (`names.size()`) to `AudioMixer` to decode sequentially via `std::ifstream`.
- **Player Impact (Source-Inferred):** Adds deterministic startup latency before the first interactive frame (not a per-frame hit).
- **Benchmark / Reproduction:** Time `Sound` constructor execution on a cold Windows SSD read.
- **Proposed Fix:** If startup time becomes noticeable, move procedural loop synthesis to a background task or load loops lazily; avoid blocking the first rendered frame.

---

## Areas Checked with No Defect Found

- **`birch_audio` (`engine/src/audio.cpp`, `engine/src/audio_output_miniaudio.cpp`):** `AudioMixer::render()` uses a lock-free triple-buffered atomic slot exchange (`exchange_.exchange(...)`) and a lock-free SPSC ring buffer (`write_`/`read_`) with **zero heap allocations, zero mutex locks, and zero file I/O** on the real-time audio callback thread. Well-engineered.
- **`domination_wire.inc` snapshot packing:** Compile-time `static_assert` checks enforce worst-case public packet size against `payloadLimit` (4096 B) across all 24 seats, parked walkers, grunts, and public drones (`domination_wire.inc:10-16`). No unbounded snapshot growth found.
- **Cached UI previews (`visuals.cpp:1395-1416`, `visuals.cpp:3651-3702`):** Both `portrait()` and `draw_loadout_item()` cache flattened `DrawList` meshes in `static` storage; `flatten()` is never called per frame.
- **Physics broadphase (`engine/src/physics.cpp`):** `PhysicsWorld` wraps Jolt's BVH/broadphase with bounded `TempAllocatorImpl{16 MiB}` and fixed body capacity (`8192`). No linear-scan collision queries were found in the engine layer.
- **Particle / burst caps (`games/bittitan/game.cpp:1353`):** `bursts_` is capped at 32 entries.
- **Terrain GPU upload ring (`engine/src/render.cpp:668-671, 1358-1421`):** Uses a bounded ring of 4 large + 16 small fenced transfer buffers, waiting only when wrapping a still-in-flight slot. No `vkDeviceWaitIdle` / per-upload full stalls found.
- **Network receipt queue (`engine/src/net_authority.cpp:210-217`):** `receiptOrder` is bounded and evicts oldest entries cleanly.

---

## Unresolved Questions

1. **GPU frame-time split for PERF-01:** What fraction of total GPU frame time at 1080p/1440p is consumed by `run_filter()` + UI `blurRegions` on Fissure and Heavenfall? (Requires GPU timestamp capture; not run in this audit.)
2. **Worst-case `SurfaceBox` count for PERF-03:** Are there any authored map layouts or upcoming changes where `emit_surfaces()` receives >1,000 boxes in a single batch?
3. **Peak `cockpit()` vertex count for PERF-06:** How many vertices and vector reallocations does the heaviest weapon/chassis model emit per frame?
4. **Live server `p95TickMicros` / `p99TickMicros` under 24-player Domination:** What is the measured host tick time with active tripwires (PERF-02) and transport route searches (PERF-05)?
