# Dangerous Cavern: the Descent boss proposal

**Status:** Proposal / open. Design only — no code, assets, or balance changes ship with this document.
**Snapshot:** researched against the `birch-0.6-netcode` branch working tree (Birch 0.6.2 / Dangerous Cavern 0.3.1 line, local build, not published). Line references may drift; re-check at implementation start. Do not read this as describing `main`.
**Companion mockup:** [DANGEROUS_CAVERN_BOSS_CONCEPT.html](DANGEROUS_CAVERN_BOSS_CONCEPT.html) — a labeled, self-contained visual fight-concept mock. It is not engine code and not a build artifact.

**Art exploration:** [What the water left behind](DANGEROUS_CAVERN_BOSS_ART_STUDY.html) compares three alternate visual directions. It does not select a replacement or change the encounter draft.

## Summary recommendation

Add one boss to the sealed chamber at the bottom of the Descent: **the Sluice Warden**,
a dormant pressure-construct of the old waterworks — a broad, cistern-fed automaton of
bronze, shale and calcite that the three key-seals were built to hold shut. It is the
quiet chamber the design already reserves ([DUNGEON_REDESIGN.md](../games/dangerous_cavern/DUNGEON_REDESIGN.md) room 5, "clear footprint for a later boss"), it is the payoff for the walk the game already authors, and it can be built almost entirely from Cavern-owned content plus existing engine mechanics.

The Ice Wand — already implemented, already reserved for a future boss
([RELEASE_0_5_8_4.md](RELEASE_0_5_8_4.md), [dungeon_items.hpp](../games/dangerous_cavern/dungeon_items.hpp)) — drops from the Warden on first defeat. That closes a promise the game has made twice and never kept.

## Why this boss, and why now

- The Descent currently ends in a deliberately empty room. Three keys open the seal
  ([descent_layout.hpp](../games/dangerous_cavern/descent_layout.hpp): `bossReturn`, `seal`, `gate`, `boss` box), the dormant arch and three seal studs already render and light one at a time ([descent_visual.hpp](../games/dangerous_cavern/descent_visual.hpp)), and the README tells the player "Beyond it are a dormant portal and a return stone, with no boss or loot" ([README.md](../games/dangerous_cavern/README.md)). The arena, the gate, the reward slot and the player expectation all exist. Only the fight is missing.
- The run's fiction — "a forgotten waterworks was built into a split in the mountain" ([DUNGEON_REDESIGN.md](../games/dangerous_cavern/DUNGEON_REDESIGN.md)) — already points at a keeper of the waterworks. The boss should be the waterworks' last maintainer, not a generic dungeon lord.
- Cavern already has three bespoke encounter controllers (Wood Troll, Seam Crab, `DungeonEncounters`) and one shared giant behaviour ([games/shared/dangerous/dangerous_giant_behavior.hpp](../games/shared/dangerous/dangerous_giant_behavior.hpp)). A boss is an escalation of patterns the team has already shipped, not a new genre of system.

## Fit with the engine–game boundary

Per [BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md](BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md) and [ARCHITECTURE.md](ARCHITECTURE.md), Birch owns reusable mechanics — entity identity, attributes, hit queries, effects, terrain edits, audio cues, rendering — and Cavern owns content, policy and presentation choices. The Warden respects that split:

| Concern | Owner | Mechanism (existing) |
|---|---|---|
| Entity identity, health, spawn | Engine (`WorldPlay`) | `spawn_mortal_entity` ([world_play.hpp](../engine/include/birch/world_play.hpp)) |
| Damage, hit confirmation, XP | Engine + Cavern rule | 1 XP per point of confirmed damage ([README.md](../games/dangerous_cavern/README.md)); XP curve is game data ([progression.hpp](../games/dangerous_cavern/progression.hpp)) |
| Attack tell → windup → strike → recover | Game (Cavern) | `DungeonEncounters::Phase` pattern ([dungeon_encounters.hpp](../games/dangerous_cavern/dungeon_encounters.hpp)); Seam Crab's committed chord ([seam_crab.hpp](../games/dangerous_cavern/seam_crab.hpp)) |
| Hit boxes, projectile/melee resolution | Engine | `birch::HitBox`, `hit_query` ([hit_query.hpp](../engine/include/birch/hit_query.hpp)) |
| Freeze / status effects (Ice Wand) | Engine primitives + Cavern meaning | `applyEffect`, `has_cavern_freeze` ([dungeon_items.hpp](../games/dangerous_cavern/dungeon_items.hpp)) |
| Room gating (no cheese past the seal) | Game | `outside_guard_room` scoped-fence pattern ([dungeon_encounters.hpp](../games/dangerous_cavern/dungeon_encounters.hpp)) |
| Co-op targeting (nearest living participant, committed tell) | Game | `EncounterParticipants` + `closest_encounter_player` ([encounter_participants.hpp](../games/dangerous_cavern/encounter_participants.hpp), [dangerous_encounters.hpp](../games/shared/dangerous/dangerous_encounters.hpp)) |
| Boss bar / HUD readout | Game presentation | `CavernPresentation` / `CavernView` ([cavern_presentation.hpp](../games/dangerous_cavern/cavern_presentation.hpp)); `EntityBarView`/`CastBar` primitives ([ui_components.hpp](../engine/include/birch/ui_components.hpp)) |
| Boss identity, stats, phases, loot, XP | Game (Cavern) | New `games/dangerous_cavern/sluice_warden.hpp`-style module; no engine edits |

**Nothing in this proposal requires an engine change to ship a credible boss.** Engine ideas are listed separately in §Optional engine support, each with what/why/boundary impact, and none is on the critical path.

## The boss: the Sluice Warden

### Identity and fiction

The waterworks did not abandon itself. When the mountain split, the Warden kept its post:
pressure-fed, bronze-ribbed, calcite-crusted, older than the village above. The three keys
do not unlock a door so much as they convince something very patient that its shift is over.
It does not hate the player; it classifies them as a leak.

Visual language: wet blue-green stone body with bronze seams (reuse the calcite/bronze
material vocabulary already in [descent_layout.hpp](../games/dangerous_cavern/descent_layout.hpp) `shape_column`), twin sluice-wheel shoulder pauldrons echoing the Rain Gallery zipline wheel (`descent::wheel`), a single central pressure-gauge eye that glows amber when charging (Lantern Shade amber is already the "charging" tell colour, [dangerous_dungeon.hpp](../games/shared/dangerous/dangerous_dungeon.hpp) `casting_eye`).

### Arena: the sealed chamber (existing geometry)

`descent::boss` = voxels `{165,22,54 → 190,39,81}` ≈ 8.3 m × 5.7 m × 9.0 m at `kWorldVoxelSize = 1/3 m` ([world_scene.hpp](../engine/include/birch/world_scene.hpp)) — a compact, tall, deliberate arena, not a sprawling raid room. Design consequences:

- The Warden is large for the room; the fight is about **reading committed tells and using the room's one central drain grate**, not kiting.
- A single arena pillar (the dormant portal arch already modelled, [descent_visual.hpp](../games/dangerous_cavern/descent_visual.hpp)) is the only hard cover. It breaks line of sight for bolt volleys, not for the sweep.
- The seal gate is the only entrance/exit; the existing `outside_guard_room` scoped-fence pattern confines the Warden to the chamber and the players to the fight until it falls or they die.
- If implementation finds the chamber too small for Phase 2's water, the fix is a game-side layout revision (new `boss` box / reshaped pocket), not an engine feature.

### Phases

Two phases, one transition, no enrage timer. Telegraphed, committed, dodgeable — the same grammar as every Cavern encounter, escalated.

**Phase 1 — "The Shift" (100% → 55%).** Methodical. The Warden walks a slow patrol of the chamber and answers proximity with committed, directional attacks:

1. **Sluice Sweep.** Directional arm sweep, Giant-style: 72-tick windup (matching Cave Giant's 72), committed arc ~0.63 rad, 17 damage. Reuses the Seam Crab rule that the chord is locked at tell-time and stepping across or away beats it ([seam_crab.hpp](../games/dangerous_cavern/seam_crab.hpp)).
2. **Pressure Bolt.** Single amber bolt, Lantern Shade profile family (8.8-class speed, 11 damage, 62-tick windup), one per ~3 s, aimed at the committed target — not a spread.
3. **Drain Pulse.** Every ~12 s the floor grate exhales: a 1.45 m aura of 7 damage for 2 s (the existing Night Shade aura radius and damage, [dangerous_dungeon.hpp](../games/shared/dangerous/dangerous_dungeon.hpp) `auraRadius`/`auraDamage`), telegraphed by a rising hiss and the gauge eye flaring. Standing on the grate is the one clearly-marked no.
4. **Grinding Advance.** If no player is in reach for ~6 s, the Warden re-roots and slams both fists: small AoE shockwave, 80-tick tell, 14 damage, brief stun-free knockback. This punishes corner-camping without adding damage types.

**Transition at 55% — "The Main Line Lets Go."** The Warden vents the chamber's stored pressure. One-time, unskippable, 4 s: screen-shake-scale light pulse (existing point-light path), steam burst (see Optional engine support §1; until then, expanding spore-style part rings in the existing `sample()`/`append_model` style), and the arena floor gains **standing water in the shallows** (terrain is static; "water" is a game-side shallow-effect zone, not a fluid sim — Birch's water simulation is for real volumes and must not be repurposed per-encounter without review). Transition is not damage. It is a breath.

**Phase 2 — "The Flood" (55% → 0).** Faster, wetter, angrier. Same verbs, tightened and overlapped:

1. **Twin Sweep.** Sluice Sweep twice in a row, second sweep mirrored. 72 + 43 ticks.
2. **Pressure Volley.** Three bolts in a fan, 10 damage each, same 62-tick windup shared — one tell, three projectiles. Encourages using the arch, not strafing.
3. **Grate Cascade.** Drain Pulse now fires every ~7 s and leaves a 3 s "flooded" state on the grate sector (move-speed attribute reduction via existing `applyEffect` on players in the zone — the same primitive the Ice Wand uses for freeze).
4. **Desperation Vent (below 20%).** Walk speed +30%, windups −15%. No new attacks. The tell language never changes; only the tempo does. Reading the fight you already learned is the final exam.

### Tuning (against current numbers)

Reference points from the shipped game ([dangerous_dungeon.hpp](../games/shared/dangerous/dangerous_dungeon.hpp), [dungeon_encounters.hpp](../games/dangerous_cavern/dungeon_encounters.hpp)):

| Actor | HP | Damage | Windup |
|---|---|---|---|
| Cave Giant (superior) | 130 | 17 | 72 |
| Seam Crab (superior) | 76.7 | 14 | 91 |
| Night Shade | 45 | 13 | 90 |
| Wood Troll | 100 | 18 | 91 |

Proposed: **Warden HP 420** (≈ 3.2 superior giants; long fight, but every attack is dodgeable and the room is small), **Sluice Sweep 17, Pressure Bolt 11, Drain Pulse 7/s, Shockwave 14**. Superior-tier durability without superior-tier burst; the fight teaches, then tests.

**XP:** Cavern awards 1 XP per confirmed point of damage. 420 XP for the kill, plus whatever chip damage both players land — comparable to clearing Sluice Basin with change, and a meaningful step toward level 10 (3261 XP, [progression.hpp](../games/dangerous_cavern/progression.hpp)). Award is per-player on confirmed hits, so co-op splits naturally and neither player is shorted by the other out-damaging them.

### Solo and local co-op

- **Targeting:** nearest living participant per committed attack, via the existing `EncounterParticipants::nearest` / `closest_encounter_player` path with the room-fence eligibility predicate already used by `DungeonEncounters::set_player_targets`. A committed tell holds its target even if the other player steps closer (the documented Seam Crab/Wood Troll rule).
- **Health scaling:** none. 420 HP in co-op means faster kills, not a spongier boss; co-op's difficulty is coordination, not attrition padding. (If playtesting says otherwise, scale HP ×1.35 for two players — a game-side constant, not an engine flag.)
- **Death/wipe:** party wipe returns both players to the bossReturn stone outside the seal with the run intact (mirroring the README's "Dungeon progress resets on quit" only for the death case: the sealed room resets, keys stay). This is a proposal; current death handling in the Descent should be verified before locking this rule.
- **Presentation:** one `CavernView`, both modes. Boss bar, phase name, gauge-eye charge and grateTelegraph are new `CavernView` fields; both producers must set them or the build fails ([README.md](../games/dangerous_cavern/README.md), [cavern_presentation.hpp](../games/dangerous_cavern/cavern_presentation.hpp)). Enemy bars/cast bars are still `OPEN` duplicated in `scripts/check_cavern_presentation.py` — the boss bar should land as a hand-off or be added to the unified path, not as a third copy.

### Loot and reward

- **First defeat (per save slot):** the **Ice Wand** (`cavern:ice_wand`, already defined, [dungeon_items.hpp](../games/dangerous_cavern/dungeon_items.hpp)) — delivering the reserved drop. Guaranteed, no RNG.
- **Subsequent defeats:** nothing mechanical (no XP beyond damage, no duplicate wands). A cosmetic "Warden's Gauge" title or inspect line is the only repeat reward. No new currency.
- **No new progression systems.** Wand tiers remain unimplemented and out of scope ([README.md](../games/dangerous_cavern/README.md)).

### Integration checklist (implementation-time, not this document)

1. New Cavern module `games/dangerous_cavern/sluice_warden.hpp` owning spec, phases, AI step, visuals — modeled on `wood_troll.hpp` / `dungeon_encounters.hpp`, registered in the Descent only.
2. Boss-room scoped fence reusing `outside_guard_room`; gate already exists (`open_seal_edits`).
3. `CavernView` fields + `CavernPresentation` hooks (boss bar, phase label, gauge charge); both modes updated or compile fails — this is the intended forcing function.
4. Reward hook in `descent_interactions.hpp` next to the seal/gate logic; Ice Wand granted via `grant_world_item` using the existing `dungeonWeaponIds[3]`.
5. Dungeon Test: spawn the Warden with `--preview descent-boss`-style shot for capture review; no save impact.
6. Tests: extend the dungeon encounter test family (see [tests/](../tests)) for phase transition, fence, and reward-once semantics.

## Alternates considered and rejected

1. **"Quarry King" — a straight Superior Cave Giant re-skin in the boss room.** Rejected: it validates the room but not the fantasy; the Descent already has Superior giants in Sluice Basin ([dungeon_encounters.hpp](../games/dangerous_cavern/dungeon_encounters.hpp) `sluiceBasin`). A re-skin boss teaches the player nothing new and squanders the sealed chamber's one-shot impact.
2. **A Night Shade matriarch / umbral boss.** Rejected: Night Shades are the overworld threat; repeating them as the finale flattens the difficulty curve's meaning (day creeps, night hunts) and their bolt-orbit grammar is already the most-used pattern in the game. Also fights the waterworks fiction.
3. **A multi-add "waves" boss (Warden + spore bells + lantern shades).** Rejected for v1: adds tuning surface and co-op targeting complexity for marginal spectacle; the two-phase single-actor design already covers every existing verb. Adds can be a Phase 2 variant later if playtests demand it.
4. **Leaving the chamber empty and shipping the Ice Wand as a chest reward instead.** Rejected: the seal, the dormant arch and three studs are authored foreshadowing; cashing them out as a chest wastes the best-built room in the game.

## Optional engine support (explicitly not required)

Each item: what it is, why, boundary impact. **None is required to ship the Warden as specified.** They are listed because the boss will expose these seams, and the boundary handoff prefers explicit extension points over Cavern-specific engine patches.

1. **Common particle/emission API** ([BIRCH_PARTICLES_RESEARCH.md](BIRCH_PARTICLES_RESEARCH.md), status: proposal, not implemented). What: game-registered burst presets on the existing projectile-impact callback path. Why: the Phase 1→2 vent and Grate Cascade want real spray; today Cavern fakes this with `sample()` part rings. Boundary impact: engine provides emitter + budget; Cavern owns presets. Risk: fill cost and transparency-layer correctness — needs the research's evidence gates before adoption. Do not block the boss on this.
2. **Unified gameplay-cue registration for game sounds** ([BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md](BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md) B4, cue IDs). What: typed per-mixer or startup-registered game cues with bounded capacity. Why: Warden wants ~4 new cues (gauge charge, sweep whoosh, grate vent, chest open) and Cavern should not keep appending to global stock-slot ranges. Boundary impact: engine owns registry plumbing; Cavern registers semantic cues at setup. Risk: low, but it is a separate review packet in the boundary handoff — do not smuggle it into the boss PR.
3. **Boss-bar view primitive in `birch::ui`** ([ui_components.hpp](../engine/include/birch/ui_components.hpp) `EntityBarView`, `CastBar`). What: a named, styled "boss bar" composition (name + bar + phase pips) or nothing at all. Why: presentation consistency solo vs co-op. Boundary impact: pure view data, like existing bars — game supplies strings and values. Preference: Cavern composes from existing `EntityBar`/`CastBar` in `CavernPresentation` first; only promote to engine if a third caller appears.
4. **Scoped arena/encounter fence as a reusable helper.** What: none — `outside_guard_room` already covers it. Listed only to say explicitly: do **not** generalize this into the engine now; one game using a pattern is not a shared contract.
5. **Terrain edit for the seal is already generic** (`submit_terrain_edit`); the Warden needs no new edit verbs. Noted so nobody adds one.

## Risks and open questions

- **Chamber size.** 8.3 × 9 m with an 8.3 m-wide boss is tight; verify with the `descent-boss` preview capture before locking Phase 2. Fallback: enlarge the `boss` box in a game-side layout revision.
- **Standing-water Phase 2.** Must remain a game-side zone + attribute; do not touch the water simulation. If it reads poorly, cut Grate Cascade's slow and keep only the damage.
- **Co-op Open items.** Enemy models, enemy bars, cast bars and hit numbers are still duplicated per mode ([RELEASE_0_6_2.md](RELEASE_0_6_2.md)). The boss bar should not become a fourth copy; land it inside the unified `CavernPresentation` path.
- **Death semantics.** Confirm current Descent death behavior (keys kept? room reset?) before wiring the wipe rule; the README only documents quit behavior.
- **XP double-count.** Verify confirmed-hit XP path (`queue_combat_experience` and the eligible-damage rule in the boundary handoff §2) so two players each get credited only for their own confirmed damage.
- **Ice Wand readiness.** `ice_wand_impact` is implemented and tested; confirm the grant path in a Dungeon Test before release, since normal Play has never granted it.

## What this proposal does not do

No code, no assets, no balance edits, no engine changes, no save-format changes, no new progression systems, no multiplayer-scope changes. Implementation, if approved, is a separate task tree with its own review against [ENGINEERING_STANDARDS.md](ENGINEERING_STANDARDS.md) and [DEVELOPMENT.md](DEVELOPMENT.md).
