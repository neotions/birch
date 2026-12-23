# BitTitan & Birch Correctness Audit Report

- **Branch / Commit:** `main` @ `6fc902ca00de65c4846c81405f074c479ebb59ab`
- **Reviewer:** `@correctness` (read-only audit against `docs/ENGINEERING_STANDARDS.md`)
- **Production code modified:** None
- **Game launched:** No (static inspection only; no GUI or interactive runs)
- **Summary:** 7 findings (0 P0, 2 P1, 3 P2, 2 P3)

---

## Findings

### COR-01 — `Game::hurt()` mutates Ares overshield and triggers conversion heal before checking `player_.shieldTicks`
- **Priority:** P1
- **Ownership:** Game
- **Location:**
  - `games/bittitan/game.cpp:1217-1247`
  - Callers that bypass `hit_player()`'s `shieldTicks` guard:
    - `games/bittitan/air_npcs.inc:282` (`steer_harpoon` → `hurt_member`)
    - `games/bittitan/titan_fields.inc:221` (`apply_field` → `hurt`)
- **Evidence:**
  ```cpp
  // games/bittitan/game.cpp:1217-1247
  if (player_.chassis == Chassis::ares) {
      if (player_.armor <= 0 || !std::isfinite(amount) || amount <= 0.F ||
          !entities_.alive(source))
          return {};
      ...
      if (kit.overshield > 0) {
          const float soaked = std::min(amount, kit.overshield);
          kit.overshield -= soaked;
          amount -= soaked;
          if (!amount) {
              player_.record_damage(incoming, tick_);
              player_.lastDamage = int(std::ceil(soaked));
              player_.damageFlash = 12;
              sounds_.hurt = true;
              return HitKind::shield;
          }
      }
  }
  if (player_.conversionTicks && player_.armor > 0 && std::isfinite(amount) && amount > 0 &&
      source != pilot_ && entities_.alive(source)) {
      restore_shield(amount);
      return {};
  }
  amount = region_damage(amount, region, player_.shields);
  if (player_.armor <= 0 || player_.shieldTicks || amount <= 0.F || !std::isfinite(amount) ||
      !entities_.applyHit(source, pilot_, birch::Attribute::health, -amount))
      return {};
  ```
- **Player impact:** While `player_.shieldTicks > 0` (invulnerability), direct `hurt()` callers (Harpoon drone dives and field effects such as napalm, mines, tripwires, cluster/barrage) still:
  1. Drain an Ares Titan's `overshield`, record incoming damage direction, set `damageFlash`, and trigger hurt audio.
  2. Convert incoming damage into shield healing on a Light Titan with `conversionTicks > 0`.
  (`hit_player()` checks `slot.player.shieldTicks` at line 1079, so standard weapon hits are unaffected, which makes this inconsistent across damage paths.)
- **Confidence:** High
- **Reproduction:** In a Domination/Roam match, activate `shieldTicks` on an Ares (with `overshield > 0`) or Light Titan (with `conversionTicks > 0`), then hit it with a Harpoon dive (`steer_harpoon`) or a `FieldEffect` (`apply_field`, non-fallout). Observe `ares.overshield` decrements / `damageFlash` triggers, or `shields.charge` heals despite `shieldTicks > 0`.
- **Proposed fix:** Guard `player_.dome || player_.critical || player_.shieldTicks` (and `player_.armor <= 0 || !std::isfinite(amount) || amount <= 0.F || !entities_.alive(source)`) at the top of `Game::hurt()` before modifying `ares.overshield` or calling `restore_shield()`.

---

### COR-02 — `CourseRecord` lacks busy timeout, schema versioning, safety PRAGMAs, and value validation
- **Priority:** P1
- **Ownership:** Game
- **Location:** `games/bittitan/record_store.hpp:7-51`
- **Evidence:**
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
                           nullptr, nullptr, nullptr) != SQLITE_OK) { ... }
      }
      int best() const {
          ...
          ticks = sqlite3_column_int(stmt, 0);
          return ticks;
      }
      bool submit(int ticks) {
          bool ok = db_ && ticks > 0 && ...
      }
  };
  ```
- **Player impact:** Violates Birch's **Storage** contract (`docs/ENGINEERING_STANDARDS.md` §2):
  1. Despite the comment explicitly promising *"including concurrent game sessions"*, `sqlite3_busy_timeout()` is never set. Concurrent `submit()` calls hit `SQLITE_BUSY` immediately and silently drop a valid personal best.
  2. Unlike `app/preferences.cpp`, there is no `PRAGMA trusted_schema=OFF`, no `PRAGMA user_version` / schema version check, no `STRICT` table, and `best()` returns raw `sqlite3_column_int()` without rejecting negative/corrupt values.
  3. Parent directory is not created before `sqlite3_open()`, so pointing at a not-yet-created profile directory disables record persistence.
- **Confidence:** High
- **Reproduction:** Open two `CourseRecord` instances against the same file, begin an `IMMEDIATE` transaction on instance A, and call `submit(100)` on instance B — returns `false` immediately. Similarly, insert `ticks = -5` manually and call `best()` — returns `-5`.
- **Proposed fix:** Mirror `app/preferences.cpp`'s initialization pattern (create parent directory, `sqlite3_open_v2`, `sqlite3_busy_timeout(db_, 50)`, `PRAGMA trusted_schema=OFF`, `PRAGMA user_version` check, `STRICT` table) and return `ticks > 0 ? ticks : 0` from `best()`.

---

### COR-03 — `PreferencesStore::write()` permanently disables persistence on any transient SQLite error
- **Priority:** P2
- **Ownership:** Engine / Shared
- **Location:** `app/preferences.cpp:181-208`
- **Evidence:**
  ```cpp
  void PreferencesStore::fail(std::string reason) {
      if (db_) {
          sqlite3_close(db_);
          db_ = nullptr;
      }
      error_ = std::move(reason);
      std::cerr << "Birch preferences: " << error_ << ". Using settings in memory.\n";
  }

  void PreferencesStore::write(const Values &values) {
      ...
      try {
          exec(db_, "BEGIN IMMEDIATE");
          ...
          exec(db_, "COMMIT");
      } catch (const std::exception &e) {
          fail(e.what());
      }
  }
  ```
- **Player impact:** If a single settings write encounters a transient error (e.g., `SQLITE_BUSY` exceeding the 50 ms timeout while two Birch/BitTitan instances are open), `fail()` closes `db_` and sets it to `nullptr`. All subsequent preference changes in that session are silently kept in memory only and lost on exit, with no retry or recovery.
- **Confidence:** High
- **Reproduction:** Hold a write lock on the preferences SQLite file for >50 ms while toggling a setting in-game; release the lock and change another setting — the second setting is never persisted.
- **Proposed fix:** On `SQLITE_BUSY` / `SQLITE_LOCKED` inside `write()`, issue `ROLLBACK` (ignoring errors if no transaction is active), log the failure, and keep `db_` open so later writes can succeed. Reserve closing `db_` for fatal/corrupt errors.

---

### COR-04 — `Game::fire_coop_pilot_ar()` attributes hits and confirmations to the solo `pilot_` instead of the firing co-op pilot
- **Priority:** P2
- **Ownership:** Game
- **Location:** `games/bittitan/game.cpp:4007` and `games/bittitan/game.cpp:1174-1189`
- **Evidence:**
  ```cpp
  // games/bittitan/game.cpp:4007
  damage(d, ar.shot.damage, hit.region);

  // games/bittitan/game.cpp:1174-1183
  if (!entities_.applyHit(pilot_, unit.id, birch::Attribute::health, -amount))
      return;
  ...
  player_.hits.confirm(tick_, ...);
  ```
- **Player impact:** In the `BitTitanPilotCoopHost` path (`pilot_coop.hpp`), shots fired by any co-op pilot record `pilot_` (the unused host template entity) as the attacker in `EntityRegistry::applyHit`, and write hit confirmation pulses to `player_.hits` / `sounds_.hit` rather than the shooting `CoopPilotState`.
- **Confidence:** High
- **Reproduction:** Code inspection of `Game::fire_coop_pilot_ar()` and `Game::damage()` — `p.entity` is never passed to `damage()` or `entities_.applyHit()`.
- **Proposed fix:** Add a `damage_from(birch::EntityHandle source, Defender &unit, float amount, unsigned region)` helper (or overload) and pass `p.entity` from `fire_coop_pilot_ar()`, skipping solo `player_.hits` confirmation when the caller is a co-op pilot.

---

### COR-05 — Non-live Domination event branch drops `SDL_EVENT_WINDOW_FOCUS_LOST` and `SDL_EVENT_KEY_UP`
- **Priority:** P2
- **Ownership:** Game
- **Location:** `games/bittitan/controls.cpp:516-565`
- **Evidence:**
  ```cpp
  if (game.domination() && !game.match().live() && !controls.paused() &&
      event.type != SDL_EVENT_QUIT && event.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      ...
      continue;
  }
  ```
- **Player impact:** During Domination `waiting`/`lobby`/`opening`/`results` stages (when not paused), `SDL_EVENT_WINDOW_FOCUS_LOST` and `SDL_EVENT_KEY_UP` are discarded before reaching the normal `switch (event.type)` handler. If a key was held down (or focus is lost) during a transition, `held_` is not updated by those events (note: stage transitions in `play.cpp` do call `controls.clear()`, which mitigates carryover across transitions, so impact is limited to intra-stage stale input state).
- **Confidence:** High
- **Reproduction:** In a Domination results/lobby screen, press Tab or arrow keys and Alt-Tab out; the focus-lost event is consumed without calling `controls.clear()`.
- **Proposed fix:** Also exclude `event.type != SDL_EVENT_WINDOW_FOCUS_LOST && event.type != SDL_EVENT_KEY_UP` from the early `continue` branch so key releases and focus loss are always processed.

---

### COR-06 — `FrameStreamReader::push_bytes()` buffer capacity check can wrap around on extreme `chunk.size()`
- **Priority:** P3
- **Ownership:** Engine
- **Location:** `engine/src/net_wire.cpp:299-301`
- **Evidence:**
  ```cpp
  bool FrameStreamReader::push_bytes(std::span<const std::byte> chunk) {
      if (buffered_bytes() + chunk.size() > maxBufferBytes_)
          return false;
  ```
- **Player impact:** Unlikely in normal socket reads, but violates Birch's boundary overflow rule (`docs/ENGINEERING_STANDARDS.md` §3.2): `buffered_bytes() + chunk.size()` wraps modulo $2^{64}$ if `chunk.size()` is near `SIZE_MAX`.
- **Confidence:** High
- **Reproduction:** Static inspection.
- **Proposed fix:** Replace with `if (chunk.size() > maxBufferBytes_ - buffered_bytes()) return false;`.

---

### COR-07 — `BitTitanPilotCoopHost::join_pilot()` increments `nextActorId_` on rejected admissions
- **Priority:** P3
- **Ownership:** Game
- **Location:** `games/bittitan/pilot_coop.hpp:265-275`
- **Evidence:**
  ```cpp
  const std::uint64_t actorId = nextActorId_++;
  const auto adm = scheduler_.admit_guest(inviteToken, displayName, actorId);
  if (adm.status == birch::net::AdmitStatus::admitted && adm.grant) {
      ...
  }
  ```
- **Player impact:** Cosmetic/ID-continuity only: rejected join attempts consume `nextActorId_` values, causing non-contiguous actor IDs (no security or gameplay authority impact). Note also `defaultPos` branches on `actorId == 1`, so if the first join attempt fails, no pilot receives the `actorId == 1` spawn offset.
- **Confidence:** High
- **Reproduction:** Call `join_pilot()` with an invalid invite token, then with a valid invite token — the first admitted pilot gets `actorId == 2` and spawns at the second position.
- **Proposed fix:** Pass `nextActorId_` without incrementing, and increment `++nextActorId_` only when `adm.status == AdmitStatus::admitted && adm.grant`.

---

## Areas Checked with No Defect Found

- **`games/bittitan/domination_wire.inc`**: Verified byte packing/unpacking symmetry for `mapIndex` high bit (`(map & 4u) << 4` vs `(matchState >> 4) & 4u`), `write_dom_pose`/`read_dom_pose` bit widths and bounds checks, `ares`/`ion`/`dome` parked defense packing, `muzzleFlash` type (`int`, so `old.muzzleFlash - ticks` is signed — no unsigned underflow), and `radarTicks` decay across round/map/life changes.
- **`games/bittitan/basin.cpp` (`BasinHost` / `BasinClient`)**: Verified `Arena::extent` (`682.67 m`) covers all Domination map bounds (`eden::groundLimit = 480`, `fissure::groundHalfX = 304`, `orbital::halfLength = 150`); verified `drone` public-to-private overflow split math matches between `snapshot()` and `apply()`; verified `controlled != slot.entity` and `targeting != slot.player.targeting` stale-input rejection; verified `switch_team` entity generation invalidation and `lobby_.members` lifetime sync.
- **`games/bittitan/domination.inc` & `domination.hpp`**: Verified `switch_team()` resets both seats via `replace_seat()`, increments `seatGeneration_`, retires parked walkers, and preserves normal spawn flow; verified `Flag::step()` neutralization-first rule; verified `step_domination()` edge clearing and `idle` timeout.
- **`games/bittitan/titan_abilities.inc` & `titan_fields.inc`**: Verified `apply_field()` checks `sameSeat` (`e.generation == seatGeneration_[e.actor]`) and `source->entity == e.source` before awarding points/confirmations; verified `drop_mines()` capacity accounting; verified `goliath` EMP core delegates to `hit_transport()` and `drone_hit()` which check `friendly()`/`team`.
- **`games/bittitan/transports.inc` & `air_npcs.inc`**: Verified `steer_harpoon()` checks `d.health <= 0` after `retire_drone()`; verified `step_transports()` fall-injury handling and re-queueing when `injury >= 80`.
- **`games/bittitan/loadout.cpp` & `spawn_picker.inc`**: Verified `Loadout::packed()`/`unpack()` round-trip; verified `Match::can_spawn(id, home)` is always `true` during live Domination so the `do/while (!allowed(focus))` loop in `spawn_picker.inc` terminates.
- **`engine/src/net_session.cpp`**: Verified `expire_disconnected_sessions()` does not invalidate `sessions_` iterators (`detach_permanent()` sets lifecycle without erasing); verified `step_host_tick()` retires detached sessions at the tick boundary; verified receipt cache wins before control-generation check for idempotent reconnect retries.
- **`engine/src/physics.cpp`**: Verified `validate_config()`, `check_position()`, and `SolidBox::translate_to()` bounds/keepClear checks in the inspected range (lines 1-250).
- **`games/bittitan/host_main.cpp`**: Verified pipe polling, `ISSUE` parsing with `std::from_chars`, and command-line option parsing.

---

## Unresolved Questions

- **Not checked in full:** `engine/src/physics.cpp` lines 251-914 (terrain collision stage & character motor internals) and `engine/src/net_authority.cpp` / `net_lobby.cpp` were not audited line-by-line within this pass.
- **Unverified at runtime:** No build, unit check, or host binary check (`bittitan_host --domination-check`, etc.) was run for these findings; all findings are substantiated by direct static source inspection at `6fc902ca00de65c4846c81405f074c479ebb59ab`.
- **`hit_transport` award path (`transports.inc:119-128`):** Transport destruction awards points directly to `seat.points`/`seat.meter`/`seat.awards` without calling `grant_points()`, so no feed entry or `kills` increment is emitted — unclear if intentional design or omission.
