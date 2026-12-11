# Birch engine/game boundary: remediation handoff

**Status:** implementation proposal, not a release or authorization to execute.  
**Snapshot:** Windows native development checkout, 2026-12-10. Checked-out branch: `cavern-0.0.5` at `901d3ca`, with local tracked edits and untracked source. Local `main`: `4832aa4`. Reported working build: Birch 0.5.8.5-alpha, Dangerous Cavern 0.1.1, Kilnfall 0.4.1. Recheck all of these at implementation start.

## Objective and non-goals

Leave Birch easier to build games with. A new Cavern creature, item, rule, puzzle, or zone should ordinarily require no edits to the engine, the stock world picker, or Kilnfall. Preserve the entity model, terrain and streaming behavior, fixed tick, and existing reusable APIs. Keep one monorepo, three distinct runtime targets, and one player-facing Windows Release location. Do not replace the engine, fork general systems into each game, or turn the shared host into another engine.

This is a behavior-preserving extraction with a source-closure repair. Do not redesign rooms, tune combat or sound, rename versions, change save formats, or implement multiplayer in the refactor. The waterfall cavern as room one and three distinct rooms beyond it are separate game design work. The experimental Giant/Crab executable is a candidate, not the released baseline. Identify which edits and assets belong to each before making the checkpoint; don't silently make the candidate canonical.

**Execution guardrails:** Read [Engineering Standards](ENGINEERING_STANDARDS.md), [Project Direction](PROJECT_DIRECTION.md), [Architecture](ARCHITECTURE.md), and [Development](DEVELOPMENT.md). Use John's local Codex on the agreed model/effort for implementation; verify the actual session settings and report them, or stop before coding and flag the mismatch. Use the existing Windows Birch checkout only; no worktrees or extra release folders. Do not reset, stash, shut down an active run, change profiles, commit to main, or push without applicable authorization. Preserve concurrent changes. Use a disposable profile inside the repo for playchecks. Do not ship private traces, agent state, build binaries, or a personal font as source.

## Ownership contract

| Layer | Owns | Must not own |
|---|---|---|
| Birch core (`engine/`) | Stable entity handles, typed attributes, effect/ability primitives, fixed-tick events/commands, collision and movement, streaming, water simulation, instance transfer, drawing, reusable audio and UI. | Exact enemies, loot, XP progression, class policy, puzzle coordinates, named game assets, or demo fixture behavior. |
| Native host (`app/`) | Window, timing, platform input, renderer/audio initialization, common presentation plumbing, and dispatch into the selected executable's composition root. | Who earns XP, resource costs, eligible foes, dungeon choices, or selecting authored enemy behavior in a common frame loop. |
| Game (`games/<game>/`) | Content, player rules, encounter composition, prices/costs, presentation choices, run modes, quest/reward state. | A fork of the engine motor, entity registry, terrain truth, or save-transaction layer. |
| Deliberately shared Dangerous content | The existing wand/bow/sword and Shade implementation that Birch Demo and Cavern intend to share; narrow, explicit extension points. | Cavern-only mana rules, reward policy, balance constants, or dependencies back into either game's composition root. |

```mermaid
flowchart TD
    Demo["Birch Demo entry"] --> Host["Native host helpers"]
    Cavern["Dangerous Cavern entry"] --> Host
    Kilnfall["Kilnfall entry"] --> Birch["Birch engine libraries"]
    Host --> Birch
    Demo --> Kit["Shared Dangerous content"]
    Cavern --> Kit
    Kit --> Birch
```

Keep native C++20 hot paths. Author repeated rules in typed data/coefficients where useful; do not create a new script language or add a per-entity callback to move ownership. Continue to give interactive actors stable entity identities and batch visual work. The simulation owns facts; rendering reads them. A fixed-tick command has one writer. Keep gameplay handlers explicit about the actor where practical for future authority work, but do not build a networking layer in this pass.

## Evidence and priorities

| ID | Priority | Finding and anchors |
|---|---|---|
| B1 | P0 | Build inputs are local-only: [CMake root](../CMakeLists.txt) includes untracked `games/kilnfall/CMakeLists.txt`; Cavern references untracked `app/cavern_descent_visual.hpp`, `games/dangerous_cavern/descent_layout.hpp` and runtime audio. A commit containing tracked edits alone would omit required inputs. No clean checkout build was run for the audit. |
| B2 | P1 | [Shared host](../app/world_main.cpp), `StandaloneSession` and `on_hit_confirmed` / `queue_combat_experience`: host contains game eligibility, alerting, class-resource wiring, dungeon lifecycle and special preview code. Cavern-version conditional blocks went from 33 at branch HEAD to 58 in the working file. Gating protects the demo binary from most Cavern code; it does not establish ownership. |
| B3 | P1 | [DangerousItems](../games/birch_demo/dangerous_items.hpp) and [DangerousEncounters](../games/birch_demo/dangerous_realm.hpp): legitimate shared lineage, but the demo weapon implementation now explicitly handles optional Cavern wand mana and its launch cue sequence. Verify that the demo's no-policy path doesn't change. Attack tell/miss hooks are not, by themselves, engine-policy leaks. |
| B4 | P2 | [Sound event slots](../engine/include/birch/sound_events.hpp), [mixer](../engine/src/audio.cpp) and [Cavern mappings](../games/dangerous_cavern/encounter_audio.hpp): spatial range is reusable; adding global numbered cue slots for each Cavern sound is the questionable part. Only Cavern and tests use slots 4–9 in the audited snapshot. |
| B5 | P2 | Inherited core policy: [WorldPlay](../engine/src/world_play.cpp) contains Laboratory fixtures, direct hit-confirm playback and a fixed drowning consequence. [Shovel rules](../engine/src/shovel_game_rules.inl) contain demo durability identity. All of these were present at `4832aa4`. Don't attribute them to the recent dungeon update or remediate them in one broad patch. |

The audited local change versus `4832aa4` was approximately 17,601 net source/build-script lines, including 8,487 untracked lines, of which about 5,994 belong to Kilnfall. Tracked engine growth was 1,925 net lines versus that base, or 440 net since `901d3ca` across 14 files. Counts are physical lines and exclude docs, media, binaries, generated and third-party material; this is inventory, not authorship or quality scoring. No untracked engine source was found. No Cavern enemy/loot/leveling policy or Kilnfall weapon/arena policy was found in the core audited paths. The current water, slide, health-cap, resource transaction, and entity-status HUD mechanisms can stay in Birch: their callers supply game meaning.

## Implementation packets, in order

### 1. Source closure and recoverable baseline (B1)

1. Record current branch, revision, cached upstream and merge base. Inventory staged, unstaged, untracked and required ignored files. Read first; compare the current candidate and release binaries' versions/hashes, pack names and asset paths without overwriting either.
2. Produce a reviewed manifest of native target sources, includes, pack builders, install rules and each required runtime asset for `world_playtest`, `dangerous_cavern` and `kilnfall`. Classify items as authored/approved, generated by a tracked recipe, approved redistributable assets, or local-only. Flag rights or provenance gaps rather than silently bundling assets. Audit sound WAVs deliberately; don't stage their whole containing directory by default.
3. Before the checkpoint, reconcile local/remote differences without changing either history and separate unrelated drafts, including any experimental combat edits, from the intended source. Ask before any consequential Git action not already authorized. Stage explicitly by manifest only when authorized; review name/status and what the staged tree can reference. Never use blanket `git add .` or a force operation.
4. Prove a documented source-only build from the exact checkpoint. Prefer existing fresh CI if the checkpoint can be tested there under authorization. If local-only and the standing workspace rules prevent an isolated build, report the staged graph audit and canonical build separately as partial evidence; do not label a build using old packs or incidental local files clean. Clean Windows package validation can be its own check; no itch upload or distribution in this handoff.

**Gate:** every enabled target has source and an asset-generation/install path in the same source snapshot. Exact version and asset manifest are reproducible. A working folder alone doesn't pass.

### 2. Move Cavern composition and player rules out of the shared host (B2)

Start with the confirmed-hit path. Extract the current eligibility and enemy-alert routing behind a Cavern-owned composition object with `WorldPlay` passed explicitly. Keep `launch.hpp::queue_combat_experience` as the shared game rule or move it once inside Cavern; make the overworld and dungeon use that same function. Retain the distinctions between training enemy, troll, night enemies, dungeon guards, and ineligible targets. Preserve the rule that XP comes from actual eligible damage, not failed hits or requested damage. An attack that resolves once must not be credited twice when listeners move.

Next move Cavern's class wiring, developer mode, soundtrack/level/presentation choices, authored encounter creation, and instance/descent lifecycle into Cavern modules. Move Cavern-specific visual adapters such as `app/cavern_descent_visual.hpp` into the Cavern target. Prefer one concrete Cavern session owner with narrow, explicit calls at existing tick/render/transition boundaries; keep generic drawing, input and common host utilities shared. If a common application loop is blocking extraction, separate the Cavern entry point and reuse small host helpers. Don't solve this by creating a generic plugin bus or a separate copy of the whole loop. `BIRCH_CAVERN_VERSION` belongs with Cavern composition/build metadata, not as a switch for game decisions spread through the common loop.

Write down the current sequence before moving it: input/intent, deterministic simulation, confirmed facts and commands, encounter/interaction updates, render snapshots, transition handling. Preserve current phase order until a separate task deliberately changes it. The session owner must outlive registrations used by its world and disconnect or destroy them before replacement; do not keep references to stack optionals across a travel boundary. Avoid callbacks that recursively mutate the same fact batch. Avoid hidden allocation per tick. Reuse the existing transfer transaction; don't recreate player inventory, health caps, effects, resource pools, or XP when mounting Cavern's destination.

**Gate:** Cavern policy lives in Cavern files/target, and the demo and Kilnfall targets have no dependency on Cavern. Show code/dependency evidence, not just fewer preprocessor directives. In Windows normal Play, use a non-Mage profile and verify starter loadout, one ordinary overworld encounter, entry, one dungeon encounter, exit, and continued XP/hit feedback. Do not kill guards by setting health to zero to prove play. Use Dungeon Test separately to verify intentionally different development behavior without touching the normal slot.

### 3. Make shared Dangerous content explicit (B3)

Move the intentionally reused item and enemy definitions/implementation into a narrow shared game-content target or directory, for example `games/shared/dangerous/`. Exact name is secondary to direction: both games may depend on it, and it depends only on Birch; the shared kit cannot include either game's adapters. Prefer moving code over cloning it. Keep item IDs, timings, callbacks, world/asset compatibility, and existing feedback stable. Preserve optional variant configuration and event hooks; keep Cavern's class gating, mana thresholds, claims about what a miss rewards, and wand audio/visual authoring in Cavern.

For wand casts, the game should provide a small action policy or use existing item callbacks. The shared action must preserve validate-on-commit semantics and the existing order between resource spend and successful projectile launch. Before selecting the seam, inspect the actual launch failure behavior: rejected or aborted casts must not charge mana or play release audio; a launched bolt emits the cue and charges exactly once; a between-windup spend cannot produce an unpaid bolt. If wiring this requires a new core transaction primitive, stop and present the generic capability and a second caller instead of adding a Cavern-specific operation to Birch.

**Gate:** test an unmodified demo wand plus Cavern casts that succeed, lack mana, lose mana during windup and fail to launch. Also check that bow release/crit and relevant Night Shade tell/miss behavior are unchanged. Show the game dependency graph after the move.

### 4. Separate follow-ups: cue IDs and inherited policies (B4, B5)

- **Cue IDs:** inventory ownership and call sites first. Keep existing stock cue identity and assets, and if two callers justify it, expose a typed per-mixer or immutable startup registration of game cues with authored range/gain. Use bounded capacity, overflow/missing-cue handling, numeric or interned IDs in the playback path, no callback-time I/O or allocation, and a compatibility mapping for existing stock cues. Cavern registers semantic cues in its game setup. Verify centred UI/player hurt, positional enemy cue pan/attenuation, unregistered cue behavior and unchanged demo stock sounds. Do not design a full audio editor or require changes from Kilnfall where it doesn't use this path.
- **Lab and shovel:** move one small fixture/rule family at a time into Demo or an explicitly named stock sample package. Preserve stable IDs for any serialized compatibility and existing demo interactions. Keep general lever/device, attribute and terrain edit APIs. Prove the same real Demo fixture works and the reusable runtime no longer has Lab-specific names for that family.
- **Breath and feedback:** separately expose a checked exhaustion/confirmed-hit fact or reuse an existing fact where it is sufficient. Keep wetness, breath sampling, reserve and fact emission in Birch; authored damage, cadence/feedback behavior should be explicit game or optional stock policy, not an unconditional rule for all games. Preserve the current Demo/Cavern defaults until their owners opt into something else. Verify surface recovery, falling water vs a submerged pool, hit vs direct health effects, and no duplicate pulses. Don't fold these into the Cavern host extraction just to make a large diff look comprehensive.

## Verification and review bar

- **Use the smallest relevant test first.** Build the affected target in Windows Release and run targeted regressions. Only broaden where a common path changed. Example targets: `dangerous_cavern_tests`, `dangerous_realm_tests`, `world_transfer_tests`, `audio_tests`; add `physics_tests` or `column_runtime_tests` only if the corresponding engine code moves or changes. Use the existing build and test entry points in [Development](DEVELOPMENT.md). A final Windows compatibility smoke should boot Birch Demo and Kilnfall if the host/shared kit/core changed. Check installed assets separately from the source build.
- **Test responsibilities, not screenshots alone.** Confirm exact executable/pack revision, input, committed facts and visible/audible results. For Cavern: show XP and hit numbers on both sides of the instance boundary, gear/resources preserved when supported, and no duplicate reward. Measure a comparable route if changes enter the fixed tick, movement, streaming or mixer hot path; avoid a new whole-world scan, synchronous I/O, or renderer-owned game state.
- **Keep evidence distinct.** Record what was checked by static inspection, a deterministic test, native visual smoke, normal play, packaging, or not tested. A chest test does not prove a fight is good; a responding window does not prove input works; a test fixture is not a clean install. Don't claim the dungeon redesign or AI quality has shipped in a boundary patch.
- **Reviewer handback:** one small, reviewable change per packet, file/target ownership table, exact baseline/commit and build output, tests run and results, playback/profile used, unresolved risks, and how to back out that packet without losing local work. Have an independent reviewer check the direction of dependencies and inspect a game rule end to end before integration. Keep the source local unless instructed otherwise.

**First task for the implementing agent:** inventory B1 and propose the exact source manifest, then show a small, behavior-preserving B2 extraction of Cavern hit/XP policy and its tests. Keep B3/B4/B5 out of that first change unless a real dependency blocks it. Explain any unavoidable scope change before implementing it.
