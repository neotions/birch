# Slop Audit Recommendations

- **Date:** 2026-12-26
- **Branch / Base Commit:** `codex/bittitan-accounts` at `HEAD` `8cebfa9` (3 commits ahead of `origin/main` `9099cce`: `28c949c`, `fe4c445`, `8cebfa9`)
- **Mode:** `AUDIT` (read-only; no source files edited, no builds/tests run)
- **Methodology:** [Find and remove AI slop](FIND_AND_REMOVE_AI_SLOP.md) and [Birch SWE Bible](BIRCH_SWE_BIBLE.md)
- **Builds / Checks:** Not run during this audit. Verification steps below cite targeted tests and checks from [Development](DEVELOPMENT.md) and auditor findings.

## 1. Scope and Coverage

### Audited (clean files)
- **`engine/`:** `world_play.cpp`, `script.cpp`, `distant_terrain.cpp`, `physics.cpp`, `ui_components.cpp`, `packed_world.cpp`, `audio.cpp`, `net_session.cpp`, `net_authority.cpp`, `net_lobby.cpp`, `net_lobby_client.cpp`, `net_wire.cpp`, `save_slot.cpp`, `terrain_delta.cpp`, `terrain_views.cpp`, `terrain_tool.cpp`, `world_items.cpp`, `world_transfer.cpp`, `column_runtime.cpp`, `terrain_collision_stage.inl`, `terrain_visual_stage.inl`, `laboratory_combat.cpp`.
- **`games/dangerous_cavern/`:** Deep-traced `provisions.hpp`, `trail_rewards.hpp`, `loot_window.hpp`, `loot_types.hpp`, `campaign_protocol.hpp`, `campaign_host.cpp`, `campaign_presentation.cpp`, `session_runtime.hpp`, `quest_rules.hpp`, `rewards_save.hpp`, `discard.hpp`, `conversation.hpp`, `brook_skills.hpp`, `dungeon_encounters.hpp`.
- **`games/shared/dangerous/` & `tests/`:** Sampled `dangerous_items.hpp`, `cavern_dungeon_reward_tests.cpp`, `cavern_campaign_network_tests.cpp`, and skip/disabled sites (`rainwatch_tests.cpp`, `cavern_campaign_network_tests.cpp`, `player_release_tests.cpp`, `content_tests.cpp`).
- **`app/`, `services/dcaccounts/`, `scripts/`:** Deep-traced clean `services/dcaccounts/` files (`campaign.go`, `profiles.go`, `identity_bittitan.go`, `feedback.go`, `server_config.go`, `transport.go`, `runtime_files.go`), sampled `app/` (`preferences.cpp`, `laboratory_capture.hpp`, `world_session_task.hpp`, `world_host.cpp` lines 1–783), and sampled `scripts/` (`package-cavern-itch.ps1`, `check.py`, `run.py`, `with-native-env.sh`).

### Skipped or Excluded from PR Candidates
- **61 dirty entries on `codex/bittitan-accounts`** (`55 M`, `1 D`, `5` untracked):
  - `docs/DOCS_INDEX.md` (M) — **not edited** by this audit.
  - `engine/include/birch/render.hpp` (M) — skipped.
  - `games/bittitan/` (38 M) and `games/shared/identity/account_join.hpp` (M) — excluded as in-flight work.
  - `manifests/bit-titans/domination.yaml` (M), `replicas/bit-titan/` (3 M + 1 D `city-roam.yaml`).
  - `scripts/package-bittitan-itch.ps1` (M) — noted under dirty-file recommendations (`APP-3`).
  - `services/dcaccounts/` (9 M: `connection_stats_test.go`, `dashboard.go`, `host.go`, `identity_bittitan_test.go`, `main.go`, `monitor.go`, `multiplayer.go`, `runtime.go`, `runtime_test.go`) — noted under dirty-file recommendations (`APP-1`, `APP-2`, `APP-6`, `APP-8`, `APP-9`).
  - Untracked: `docs/BIRCH_SWE_BIBLE.md`, `docs/FIND_AND_REMOVE_AI_SLOP.md`, 2 files under `docs/research/bittitan/`, `games/bittitan/materials/map-olympus.png`.
- **Un-audited subtrees:** `games/birch_demo/`, `games/johnmon/`, `games/exclusive_casino/`, `games/fabric/`, `engine/shaders/`, `engine/assets/`, `lucide_paths.inl`, `voxel_texture_assets.inl`.

## 2. Prior Audit and Unmerged Branches Cross-Reference

### Existing `swarm_reports/` Audit (`main @ 6fc902ca`)
Five prior report files already document **30 findings** (28 corroborated, 2 refined):
- [correctness.md](../swarm_reports/correctness.md): `COR-01` (`Game::hurt` shieldTicks), `COR-02` (`CourseRecord` SQLite, dup `ARCH-03`), `COR-03` (`PreferencesStore::write`), `COR-04`/`COR-07` (`pilot_coop.hpp`), `COR-05` (non-live Domination events), `COR-06` (`net_wire` `size_t` wrap).
- [performance.md](../swarm_reports/performance.md): `PERF-01` (blur chains), `PERF-02` (`tripwire_pylons` physics queries), `PERF-03` (`emit_surfaces` O(N^2)), `PERF-04` (HUD raycasts), `PERF-05` (route search), `PERF-06` (`cockpit` DrawList), `PERF-07` (discarded `draw_game` UI), `PERF-08` (startup audio).
- [architecture.md](../swarm_reports/architecture.md): `ARCH-01` (checks in prod binaries), `ARCH-02` (unused `pilot_coop.hpp`), `ARCH-03` (`CourseRecord`), `ARCH-04` (`.inc` graph), `ARCH-05` (global `fighterCeiling`), `ARCH-06` (hardcoded audio cue list), `ARCH-07` (`--heavenfall-views` guard).
- [research.md](../swarm_reports/research.md): `RES-01` (audio cue/loop caps), `RES-02` (voice drops/hard clip), `RES-03` (`MP_TURN_RUBBER_BANDING.md` stale), `RES-04` (`FISSURE.md` scale/ceiling), `RES-05` (sky/pit constants), `RES-06` (snapshot headroom), `RES-07` (`compact()` clamp), `RES-08` (stale docs).
- [verifier.md](../swarm_reports/verifier.md): triage verification for the 30 findings above.

**Overlap with this audit:**
- **`APP-5` == `COR-03` (`EXISTING`):** `app/preferences.cpp:150,185-211` (`PreferencesStore::write`/`fail` disabling persistence on transient `SQLITE_BUSY`) is already tracked as `COR-03` in [correctness.md](../swarm_reports/correctness.md#L100).

### Unmerged Remote Branches (not merged into `origin/main`)
- `origin/fix/cor-01-hurt-shieldticks` (`68d5ae5`)
- `origin/fix/cor-02-course-record-sqlite` (`aef00a0`)
- `origin/fix/cor-05-domination-events` (`14f56c7`)
- `origin/fix/cor-06-net-wire-overflow` (`d64d652`)
- `origin/fix/arch-07-heavenfall-views-guard` (`30a2a3e`)
- `origin/docs/res-03-08-stale-bittitan-docs` (`9f79532`)
- `origin/docs/persistent-multiplayer-lobbies` (`b374f43`)

Recent merged PRs in `origin/main`: `#48` (`codex/pilot-tactics`), `#46` (`codex/bittitan-docker-copy`), `#45` (`codex/bittitan-k3s-starters`), `#44`.

## 3. Low-Hanging Fruit PR Candidates

All **13** verified `PR-CANDIDATE` items below are in **clean files**, high-confidence, and behavior-preserving. They are grouped into 6 small, logical PR batches.

### PR 1 — Water Movement Hysteresis (`ENG-1`, recommended first PR)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `ENG-1` | [`engine/src/world_play.cpp:547-551`](../engine/src/world_play.cpp#L547-L551) | `classify_water_movement` | 4 hysteresis thresholds (`.68F/.92F/.06F/.13F`) packed into a nested ternary with no comment. Changing `previous != dry` to `== wading` sends a swimmer at `0.08F` straight to `dry`. | Name `swimThreshold` and `wadeThreshold`, keep swim check first, add a brief hysteresis comment linking `actor_motion` (`:1473-1476`). | Direct/unit check of all 3 previous states at `.05/.06/.08/.13/.68/.80/.92` and adjacent floats, plus existing cavern/column water tests (see `ENG-10` for table test gap). |

### PR 2 — Engine Parsing, LOD, and Motor Branches (`ENG-2`, `ENG-3`, `ENG-4`)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `ENG-2` | [`engine/src/script.cpp:219-221`](../engine/src/script.cpp#L219-L221) | Effect manifest parsing | 5-branch nested ternary mixes unconditional keys (`move`/`jump`/`breath`) with `periodic &&` guards on `health`/`wet`, risking a dropped guard or misread fallback `Attribute::count`. | Extract `parse_effect_attribute(std::string_view key, bool periodic)` using `if`/`else if`. | `content_tests` (valid/invalid effect attributes; non-periodic `health`/`wet` still rejected). |
| `ENG-3` | [`engine/src/distant_terrain.cpp:132,294-295`](../engine/src/distant_terrain.cpp#L132) | `DistantTerrain::adopt` | Nested ternaries for LOD `step` (`:132`) and midpoint vertex lookup `face < 2 ? ... : ...` (`:294-295`) relying on implicit face IDs `0..3` paired with `:300-303`. | Small `switch (lod)` for `step` and `switch (face)` for `mid`. | Distant terrain seam/edge tests comparing all 4 faces at `stride == 1` and `stride == 2`. |
| `ENG-4` | [`engine/src/physics.cpp:714-716,775-777`](../engine/src/physics.cpp#L714-L716) | `Motor::fixed_step` | `speed_scale == 1.F` sentinel decides sprint vs `medium.walk_scale`, and a 3-level nested ternary picks acceleration with unnamed `6.F`. | Expand acceleration to `if / else if / else`, name `6.F` (e.g., `kSwimAcceleration`), and comment the `speed_scale == 1.F` sentinel. | Existing motor/physics/swimming regression checks. |

### PR 3 — Engine UI, Halo Indexing, and Audio Ranges (`ENG-5`, `ENG-6`, `ENG-7`)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `ENG-5` | [`engine/src/ui_components.cpp:198`](../engine/src/ui_components.cpp#L198) | `EntityBar::draw` | Nested ternary `(thin ? (view.caption.empty() ? 60.F : 102.F) : 78.F) * scale` mixes layout modes and unnamed pixel constants. | Extract named float constants or an `if (thin)` branch. | Visual/layout check of thin captioned, thin uncaptioned, and standard bars. |
| `ENG-6` | [`engine/src/packed_world.cpp:710-711`](../engine/src/packed_world.cpp#L710-L711) | `PackedSource` fill lambda | Repeated nested ternary `x == 0 ? 0 : x == side - 1 ? 2 : 1` for `x` and `z`. | Extract local `neighbor_axis(int coord, int side)` helper. | Packed world halo/boundary read tests. |
| `ENG-7` | [`engine/src/audio.cpp:64-65,303-304`](../engine/src/audio.cpp#L64-L65) | `footstep_pcm`, `update_ambience` | Nested ternaries for `grass`/`dirt`/default texture blend and `drop`/`creek`/`shore` attenuation distances (`5.5F`/`7.5F`/`24.F`). | Use `switch (cue)` or `if / else if`. | Audio unit tests / clip synthesis determinism check. |

### PR 4 — Dangerous Cavern Comment Cleanups (`GAME-1`, `GAME-3`)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `GAME-1` | [`games/dangerous_cavern/campaign_protocol.hpp:493`](../games/dangerous_cavern/campaign_protocol.hpp#L493) | `encode(const PublicView &)` | Stale comment says `v13` directly above `wire::publicViewV21 : wire::publicViewV20` (`:247-248`). | Update `v13` -> `v21`. | Comment-only diff. |
| `GAME-3` | [`games/dangerous_cavern/campaign_host.cpp:1311-1314`](../games/dangerous_cavern/campaign_host.cpp#L1311-L1314) | `LocalHost::Impl::simulate` | Duplicate narration comment on consecutive lines (outside and inside `if (!stepped && !guest.motionLive)`). | Delete the inner duplicate comment. | Comment-only diff. |

### PR 5 — Dangerous Cavern Nested Ternaries (`GAME-4`, `GAME-5`, `GAME-6`)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `GAME-4` | [`games/dangerous_cavern/dungeon_encounters.hpp:415-421,696-711,751-756`](../games/dangerous_cavern/dungeon_encounters.hpp#L415-L421) | Encounter AI/stats | 4–6-way nested ternaries encode `hitRadius`, `bodyHeight`, `windup`, `attack` range, `committed` point, `EncounterSound`, `moveSpeed`, and `recovery` across ~340 lines. | Replace with `switch (a.kind)` helpers or a static spec table preserving evaluation order. | Cavern encounter tests verifying unchanged timings/reach per `Mob`. |
| `GAME-5` | [`games/dangerous_cavern/brook_skills.hpp:353-356,369-370,393,403-406`](../games/dangerous_cavern/brook_skills.hpp#L353-L356) | `input` | Nested ternaries obscure cutting/cooking yield tiers and XP; `w.site == 7` is unexplained. | Expand to `if`/`else` blocks and name site 7 and tier thresholds. | Brook skill tests at levels 1, 3, 7, 10 (practice vs fish, clean vs miss). |
| `GAME-6` | [`games/dangerous_cavern/conversation.hpp:220-224,236-242`](../games/dangerous_cavern/conversation.hpp#L220-L224), [`provisions.hpp:222`](../games/dangerous_cavern/provisions.hpp#L222) | Quest hint chains | Nested ternaries use raw bitmasks (`p.claimed & 1U`, `4U`, `8U`) and magic stages (`cave.fishery == 0/1`, `cave.snags == 1/2`). | Name the cache claim bits in `Provisions` or `trail` and use explicit `if`/`else` or helpers. | Verify dialogue text unchanged across quest stages. |

### PR 6 — `dcaccounts` Campaign Event Error Consolidation (`APP-7`)

| ID | File:Line | Symbol | Problem | Smallest Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `APP-7` | [`services/dcaccounts/campaign.go:190-196,206,239`](../services/dcaccounts/campaign.go#L190-L196) | `campaign.readEvents` | `class` (`err`) and `xp` (`xpErr`) are parsed at `:190-191`, sibling errors checked at `:195`, while `err`/`xpErr` are checked 44 lines later at `:239` (with `err` shadowed at `:206`). | Move `err != nil || xpErr != nil` check from `:239` to `:195` alongside sibling field checks. | `go test ./...` in `services/dcaccounts/` including malformed `class` and `xp` fields. |

## 4. Recommended Substantive Changes (`DOC-REC`)

The **14** `DOC-REC` items are split between clean-file substantive/test-gap work and items touching dirty files on `codex/bittitan-accounts`.

### 4a. Clean-File Substantive Fixes and Test Gaps (8 items)

| ID | File:Line | Symbol | Issue | Recommended Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `GAME-2` | [`games/dangerous_cavern/campaign_protocol.hpp:468`](../games/dangerous_cavern/campaign_protocol.hpp#L468) | `decode_intent` | Checks raw literal `value.slot != 255` (the "take all" sentinel for `Action::loot`). Do **not** reuse `LootView::closed` (`loot_types.hpp:13`), which is the sentinel for `LootView::source` (closed panel). | Define a dedicated constant (e.g., `takeAllLootSlot = 255`). | `CavernCampaignWire` intent tests (`takeAllLootSlot` accepted, `slot = 9` rejected). |
| `ENG-8` | [`engine/src/net_authority.cpp:9-32`](../engine/src/net_authority.cpp#L9-L32) vs [`net_session.cpp:17-26`](../engine/src/net_session.cpp#L17-L26) & [`net_wire.cpp:22-25,68-76`](../engine/src/net_wire.cpp#L22-L25) | `percentile`, `append_u64_le`, `read_u64_le` | `percentile()` is duplicated verbatim; `net_authority.cpp` reimplements u64 LE encode/decode with non-overflow-safe `offset + 8 > bytes.size()` (`:15`), whereas `net_wire.cpp:40` checks `n <= data.size() - offset`. | Share `percentile` and LE helpers from a common internal header or `net_wire.hpp`. | `net_authority` / `net_session` / `net_wire` tests, including truncated buffers. |
| `ENG-9` | [`engine/src/net_lobby_client.cpp:73,97`](../engine/src/net_lobby_client.cpp#L73) vs `:155,180-198` | `LobbyClient::Impl::connect`, `submit`, `poll` | `poll(now)` accepts synthetic `Clock::time_point now`, but `connect()` and `submit()` stamp `responseBy` using `Clock::now()`, causing false or missed timeouts under synthetic clocks. | Accept/pass `now` (defaulted to `Clock::now()` for API compatibility) or arm `responseBy` on the first `poll(now)` after sending. | Lobby client timeout test with synthetic `now` before and after `responseTimeout`. |
| `ENG-10` | [`engine/src/world_play.cpp:547-551`](../engine/src/world_play.cpp#L547-L551) | `classify_water_movement` (test gap) | Scene tests (`tests/cavern_layout_tests.cpp:359,364,383,395`, `tests/column_runtime_tests.cpp:742,749`) do not test the `0.08F` swimmer-to-wader boundary across all 3 previous states. | Add a focused table test covering all 3 previous `WaterMovement` states across `.06F/.13F/.68F/.92F`. | Run new table test. |
| `GAME-7` | [`games/dangerous_cavern/loot_window.hpp:51-55`](../games/dangerous_cavern/loot_window.hpp#L51-L55), [`trail_rewards.hpp:197-205`](../games/dangerous_cavern/trail_rewards.hpp#L197-L205) | `LootWindow::sync`, `take_loot` | Partial Take All with a full coin purse returns `true` (`took = !receipt.empty()`), so `campaign_presentation.cpp:507` skips `loot.rejected(...)` and `LootWindow::sync` shows a generic `"Some items didn't fit. You can come back for them."` message, hiding the `purseFull` reason. | Behavior change (separate PR): propagate host `bag.message` or an explicit partial-reason when `pendingAll_` completes with `next.remaining != 0`. | Take All with full purse + valid potion; assert reason shown and remaining row intact. |
| `GAME-8` | [`games/dangerous_cavern/rewards_save.hpp:32-44,85-105`](../games/dangerous_cavern/rewards_save.hpp#L32-L44), [`session_runtime.hpp:800`](../games/dangerous_cavern/session_runtime.hpp#L800) | `RewardsSave::poll`, `flush` | Transient `SaveSlot::replace` failure or `std::async` exception sets `failed_ = true`, permanently disabling background retries in `poll()`. `flush()` (`:104-105`) does not update `committed_`/`read_` on success if called more than once. | Document the latch or add bounded retry backoff; update `committed_`/`read_` after a successful `flush()`. | Inject transient write failure, advance ticks, verify retry behavior and double-`flush()` consistency. |
| `GAME-9` | [`tests/cavern_dungeon_reward_tests.cpp`](../tests/cavern_dungeon_reward_tests.cpp), [`tests/cavern_campaign_network_tests.cpp`](../tests/cavern_campaign_network_tests.cpp) | Loot tests (test gap) | Direct `trail::take_loot` and `Action::loot` wire paths are tested, but nothing drives `LootWindow::input()` -> `take_request()` -> `sync()` or the `purseFull` branch at `trail_rewards.hpp:158-161`. | Add a focused `LootWindow` unit test covering partial Take All (bag-full and purse-full) and stale-serial rejection. | Run new unit test. |
| `APP-4` | [`services/dcaccounts/profiles.go:257`](../services/dcaccounts/profiles.go#L257) vs `:287-296` | `profileStore.current` | Dual-slot `.a`/`.b` load check in `current()` checks only `a.XP < b.XP`, while `save()` (`:287-296`) checks all progress fields (`Skills`, `Unlocks`, `ReturnUntil`, `MatterUntil`). | Share a single `profileRegressed(previous, next)` helper between `current()` and `save()`. | Unit test in `profiles_test.go` with valid-checksum slots where `seq+1` raises XP but drops an unlock bit. |

### 4b. Dirty / In-Flight `codex/bittitan-accounts` Items (6 items)

Fold these into the active `codex/bittitan-accounts` work rather than splitting them into separate PRs against modified files:

| ID | File:Line | Symbol | Issue | Recommended Remedy | Verification |
| --- | --- | --- | --- | --- | --- |
| `APP-1` | [`services/dcaccounts/dashboard.go:227`](../services/dcaccounts/dashboard.go#L227) | `dashboard.render` | Unstaged diff updated `:196` and `:206-207` to `monitorCapacity()`, but `:227` still hardcodes `fmt.Sprintf("%d / 5", v.Online)`. | Change to `fmt.Sprintf("%d / %d", v.Online, monitorCapacity())`. | Extend `TestMonitorTableAndHistory` (`APP-9`). |
| `APP-9` | [`services/dcaccounts/runtime_test.go:208-214`](../services/dcaccounts/runtime_test.go#L208-L214) | `TestMonitorTableAndHistory` | Asserts `"Cinder Harbor"` and `"0.241 ms"` but never checks the `Players` cell capacity (`3 / 24`), so it passed on `3 / 5`. | Assert `strings.Contains(table, fmt.Sprintf("3 / %d", monitorCapacity()))` for `w >= 65`. | Fails before `APP-1`, passes after. |
| `APP-2` | [`services/dcaccounts/dashboard.go:225`](../services/dcaccounts/dashboard.go#L225) | `dashboard.render` | Wide BitTitan monitor still hardcodes `"Cinder Harbor"` in the `World` row (stale after shift to Domination + featured map `--featured`, default `olympus`). | Thread active map metadata into `runtimeSample` or update label, and update `runtime_test.go:210`. | `go test -tags bittitan ./...` in `services/dcaccounts/`. |
| `APP-3` | [`scripts/package-bittitan-itch.ps1:48`](../scripts/package-bittitan-itch.ps1#L48) | `Start-BitTitan.cmd` generation | Unquoted `%BITTITAN_FEATURED%` on `:48` (`:47` sets the default), allowing argument splitting or `cmd.exe` metacharacter injection. | Quote it: `--featured "%BITTITAN_FEATURED%"`. | Test launcher with `BITTITAN_FEATURED=olympus` and `BITTITAN_FEATURED="olympus foo"`. |
| `APP-6` | [`services/dcaccounts/multiplayer.go:79-82`](../services/dcaccounts/multiplayer.go#L79-L82) | `queryStatusFor` | Inverted comment says `"The generic probe also understands older five-seat server bundles."`, whereas lines `80-82` actually promote `limit` from `5` (`playerLimit`) to `24` (`dominationLimit`). | Rewrite comment to describe the `5 -> 24` promotion accurately. | Comment-only; `go test ./...` in `services/dcaccounts/`. |
| `APP-8` | [`services/dcaccounts/runtime.go:150`](../services/dcaccounts/runtime.go#L150), [`dashboard.go:113,153`](../services/dcaccounts/dashboard.go#L113) | Tick/heartbeat constants | Bare `7200`, `120`, and `8334` encode 120 Hz assumptions without named constants. | Name `hostTickHz = 120`, `logHeartbeatTicks = 60 * hostTickHz`, `tickBudgetMicros = 8334`. | `TestRuntimeLogCadence` and `TestMonitorTableAndHistory`. |

## 5. Verified `KEEP` Notes

Do not re-flag these in future sweeps:
- **13 `catch (...)` blocks in `engine/`** (`column_runtime.cpp:117,134`, `packed_world.cpp:954`, `physics.cpp:255`, `render.cpp:1806`, `world_items.cpp:94,204,695`, `world_play.cpp:809`, `world_transfer.cpp:178`, `terrain_collision_stage.inl:141,185`, `terrain_visual_stage.inl:41`): intentional rollback-and-rethrow or worker `current_exception()` capture.
- **`engine/src/net_session.cpp:166-170`:** `found == sessions_.end()` + `detached` is reachable because `std::erase_if(sessions_, ...)` at `:360` retires detached entries at tick boundaries while keeping IDs in `retiredSessions_`.
- **`engine/src/net_lobby.cpp:136-138`:** double `can_start()` guard protects the async tick gap (matches [Birch SWE Bible](BIRCH_SWE_BIBLE.md)).
- **`services/dcaccounts/main.go:46-48`:** ignored `netip.ParseAddr` errors are validated by `validIP` at `:49`.
- **`tests/` skip/disabled sites** (`rainwatch_tests.cpp:404`, `cavern_campaign_network_tests.cpp:1009,2666,2713`, `player_release_tests.cpp:2186,2205`, `content_tests.cpp:287`): legitimate opt-in benchmarks, external fixture guards, optional fonts, or symlink privilege fallbacks.
- **`services/dcaccounts/identity_bittitan.go`:** sound SQLite `STRICT`, `user_version`, `SetMaxOpenConns(1)`, `LevelSerializable`, `ON CONFLICT ... DO NOTHING RETURNING`.
- **`services/dcaccounts/feedback.go` & `runtime_files.go`:** solid bounds, symlink checks, and Windows close-before-rename.
- Also checked clean: `engine/src/terrain_views.cpp:14-23`, `engine/src/save_slot.cpp`, `engine/src/terrain_delta.cpp`.

## 6. PR Creation Blockers

- **`gh` CLI is not installed** on this machine (not on `PATH`, `C:\Program Files\GitHub CLI\gh.exe` does not exist). Opening PRs requires installing/authenticating `gh`, pushing a branch and opening via the GitHub UI, or using another sanctioned flow.
- **Dirty checkout on `codex/bittitan-accounts`:** 61 unstaged/untracked entries are present. Avoid branching or committing mixed dirty edits into unrelated PRs.
- **No worktrees:** [AGENTS.md](../AGENTS.md) prohibits git worktrees and alternate release folders without explicit user approval.
