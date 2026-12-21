# Birch & BitTitan Session Notes

*Date: 2026-12-19*

---

## 1. BitTitan: New Energy-Weapon Titan — **QUASAR**

- **Selected Name:** **QUASAR** (spiritual successor to Titanfall 2's Ion; fits alongside *Vector, Orion, Sledge, Lynx, Ares, Dart,* and *Goliath* as the missing dedicated energy-weapon archetype).
- **Wire-Format Catch Before Implementation:**
  - `games/bittitan/game.hpp` (lines 29–31) currently has 8 chassis (`0..7`) and enforces:
    ```cpp
    static_assert(deploymentCount <= 8); // Three chassis bits on the wire.
    ```
  - Adding **QUASAR** as Chassis #9 will require expanding the chassis field on the wire to 4 bits and bumping the multiplayer protocol version.
- **Open Design Questions for QUASAR:**
  - Weight class, HP/shield pool, and dash count.
  - Core identity mechanic (e.g., shared capacitor/energy pool vs. standard ability cooldowns) so it feels distinct rather than a flat reskin.
  - Full kit: Primary, Ordinance (`1`), Tactical (`2`), Defensive (`3`), Core (`4`), and visual silhouette/beam effects (leveraging existing `Trail::beam` and `birch::draw_world_glow`).

---

## 2. Engine Drift Audit: BitTitan Sprint vs. Dangerous Cavern

Audited git history from `74938cd` (last commit touching `games/dangerous_cavern/main.cpp`) through `HEAD` (`df4e9f2`) plus the current working tree.

- **Overall Verdict:** Clean win for Birch's engine/game boundary. All 11 uncommitted working-tree files are isolated inside `games/bittitan/`, and every engine/shared change since `74938cd` was additive or build-guarded. No obvious API breaks.

### Items to Verify in Dangerous Cavern
1. **Reversed-Z depth & foreground viewport split (`5e7c19d` in `engine/src/render.cpp`):**
   - Main pass switched to reversed depth (`clear_depth = 0`, `COMPAREOP_GREATER`), world/foreground split moved to `[0, 0.5]` / `[0.51, 1.0]`, and foreground ortho Z flipped (`vp[10] = -1, vp[14] = 1`).
   - *Check:* Cavern foreground held models (torch, wand, bow, sword, shield) and distant terrain/translucent water in Birch Brook, Knockwater, and Strange Dimension.
2. **Projectile glow guard change (`d6fe8ab` in `app/projectile_visual.hpp` & `engine/include/birch/world_glow.hpp`):**
   - `draw_world_projectile` now delegates to `birch::draw_world_glow`, which strictly requires `gain > 0.F && gain <= 1.F` (previously only `gain > 0.F`).
   - *Check:* Confirm no Cavern call site passes `gain > 1.F`, and eyeball wand bolts visually.
3. **Shared account/lobby tooling (`games/shared/identity/account_join.hpp` & `services/dcaccounts/`):**
   - Domination/transport changes are gated behind `!persistentCharacters` and `if constexpr (requires ...)`.
   - *Check:* Build and run `go test ./...` under the default `!bittitan` build tag.
4. **Co-op snapshot/ack timing:**
   - Cross-check `games/dangerous_cavern/coop_session.hpp` against the odd-tick snapshot / ack-before-simulate pattern diagnosed in `docs/research/bittitan/MP_TURN_RUBBER_BANDING.md`.

### Free Engine Wins & Unused Primitives for Cavern
- **Already inherited:** incremental TCP frame decoding in `engine/src/net_loopback.cpp` (better resilience to render stalls), `kMaxGameSoundCues` raised `64 -> 80` (`engine/include/birch/audio.hpp`), and improved distant-ridge depth precision from reversed-Z.
- **Available if wanted later:** `engine/include/birch/net_lobby.hpp`, `engine/include/birch/recharge.hpp`, `engine/include/birch/vision.hpp`, and `CameraView::roll` / `axes()` in `engine/include/birch/render.hpp`.

**Unverified:** This audit was source/diff inspection only. Building `dangerous_cavern`, running its CTests, checking `--cavern-preview` captures, and running `go test` in `services/dcaccounts` remain to be run.

---

## 3. Dangerous Cavern Design Review

Based on `games/dangerous_cavern/README.md`, `games/dangerous_cavern/WORLD_DESIGN.md`, and `docs/DANGEROUS_CAVERN_0_5_1_PLAN.md`:

- **Core Strengths:**
  - Place-first, watershed-driven world building (*From Ice to Sea*, Birch Brook → Drowned Orchard → Gullrock Light, Snowcap → Bell of Winter, weather fronts shifting rain to snow across elevation).
  - *Strange Dimension* ("three local wounds") quietly echoing/borrowing pieces of the valley without heavy-handed exposition.
  - Grounded, honest, understated naming (*Peaceful Realm*, *Hazardous Realm*, *Dangerous Cavern*, *Strange Dimension*) that lets the game's deeper weirdness land as a genuine surprise.
  - Cozy skilling loops + opt-in Rogue's Den PvP ring + enforced `CavernPresentation` solo/co-op unity.
- **Key Risks / Next Priorities:**
  - Avoid adding more surface systems before dialing in the first 15 minutes (combat feel, telegraphs, blind navigation).
  - Run a true **blind first-time player walk** without route hints to validate that unmarked terrain/audio cues actually guide someone who didn't build the map.

---

## 4. Honest Technical Assessment of Birch & BitTitan

### Genuinely Notable
- **Graphics (`engine/src/render.cpp`):** Reversed-Z D32 float depth, disjoint `[0, 0.5]` / `[0.51, 1.0]` foreground depth split, frustum-culled packed terrain + distant LOD, sun shadows, post-MSAA-resolve sharp UI.
- **Netcode Budgets (`games/bittitan/basin.cpp`):** Compile-time `static_assert` 4,096-byte snapshot budgets, 1/32 m fixed-point quantization, angle quantization, bitfield reuse, graceful cosmetic trimming.
- **Streaming & Boundaries (`engine/src/chunk_streamer.cpp`):** Region-quantized prefetch/retain hysteresis, ticket invalidation, multi-observer support, and five distinct games sharing the same native core cleanly.
- **Engineering Discipline:** Deterministic headless tests, replay verification, and measurement-backed bug reports.

### Real Ceilings & Tech Debt to Know About
1. **Immediate-mode CPU dynamic geometry (`games/bittitan/visuals.cpp`):** Dynamic models are rebuilt as raw CPU vertices and rotated on the CPU every frame. Works well for current low-poly stylized mechs/actor counts, but scaling actor count or mesh detail will eventually need static mesh buffers + GPU instancing/transforms.
2. **TCP (+ Go TLS relay) for twitch FPS gameplay (`engine/src/net_loopback.cpp`, `services/dcaccounts/transport.go`):** Pragmatic and clean for LAN/low-loss connections, but vulnerable to TCP head-of-line blocking under real Wi-Fi packet loss; unreliable UDP (or QUIC datagrams) is the eventual competitive-FPS upgrade.
3. **BitTitan chassis struct & `.inc` sprawl:** Chassis-specific fields are piling onto `Player` with big `.inc` files (`visuals.cpp` 3.3k lines, `basin.cpp` 1.3k lines) — worth tidying before or while adding QUASAR.

---

## 5. Vision, Craft & Next Steps

- **Birch's Core Identity:** A bridge between **creator magic** (letting others skip boilerplate and bring worlds to life) and **mechanical sympathy** (caring about every CPU instruction, byte, and millisecond).
- **Upcoming Synergy:** Taking **AOS at Georgia Tech** next semester pairs directly with Birch's threading, memory, streaming, and networking internals.
- **Working Style Going Forward:**
  - Straight-talk honesty—always separate verified results from unverified assumptions.
  - Pair real mechanical checks with fresh-context / cross-model diff audits.
  - Learn and take full ownership of generated subsystems one piece at a time (walking through engine internals or hand-writing new features like **QUASAR** with interactive review).
