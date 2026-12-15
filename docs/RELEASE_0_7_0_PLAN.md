# Birch 0.7.0 integration plan

**Integration plan · 14 December 2026 · branch `0.7.0` at `7617690`**

The [candidate record](RELEASE_0_7_0.md) tracks implementation, evidence and remaining qualification. The Windows x64 build moves Birch from 0.6.8 to 0.7.0, Dangerous Cavern from 0.4.8.1 to 0.4.9 and BitTitan from 0.7.1 to 0.7.2. Rainwatch Bend ships inside Birch Demo. See [input timing](CAVERN_INPUT_TIMING.md) for the before and after comparison.

## Dispatch

**I coordinate integration and three worker slots.** Start two developers on concrete Cavern work and one on the renderer. Get connection diagnostics into a test build early so we can collect evidence while building the other features. Start the BitTitan audit from current captures, then improve only the parts that fall short.

| Handoff | Worker 1 · graphics | Worker 2 · games | Worker 3 · campaign, then weather | Integration lead |
| --- | --- | --- | --- | --- |
| Before edits | Identify deterministic views and check depth support | Trace Cavern HUD and Brook actions | Map connection, resume and XP events | Record revision, dirty paths, binaries, packs and repeatable **pre-change** frames, audio and timings. Capture Play and Host Local input before graphics changes |
| First assignments | G1 · neutral profiles and effect capability probe | D1 · buffs, inspection, roles and regressions | D2 · disconnect reproduction, diagnostics and XP capture | Lock interfaces, integrate host input and HUD, schedule isolated two-client runs |
| As each slot clears | G2 · banding, bloom and soft blend | D3 · Brook fixes and peer torch | W1 · dry packed Rainwatch and weather profile | Integrate picker, launcher and pack checks. Connect the graphics lab to G1 |
| Next | G3 · sunlight shadows, then depth effects | D4 · cave actors, connection fixes and progression | W2 · sky, exposure and moving front | Integrate weather and sound, compare matched views, run Cavern routes |
| Feature completion | Finish G3 and qualify effects per game | T1 · BitTitan audit, profile wiring, improvements and replays | W3 · walk, timing, performance and teardown | Verify all three integrations, complete packaging and rerun cross-game checks |
| Candidate | First available slot becomes an independent reviewer | Remaining owners resolve findings | Recheck affected routes on the frozen build | Verify artifacts and present a single release decision to John |

**Advance on handoff, without waiting for the other columns.** D2 hands the campaign files to the Cavern owner once the reproduction harness and diagnostics work. A live disconnect need not recur before W1 starts. Pull T1 forward if another slot opens first. Run it against Current, then repeat visual checks after G3. Use spare capacity for early independent review or another Cavern fix with separate files.

The longest shared dependency is the renderer. Freeze G1's per-view profile and supported effects before the lab and game integrations. W1 can bake the dry world independently. W2 needs the authored and packed profile to agree, and visible rain needs reliable shelter data. Cavern fixes stay on Current until they pass on their own. The final comparison combines the changes.

## How I keep the checkout safe

- **One writer per file.** I own root CMake and `cmake/`, `app/world_host.*`, shared input, menus and launcher, `games/birch_demo/world_packs.hpp`, packaging, release metadata and the shared developer panel. Workers own their modules and focused tests below. T1 alone edits `games/bittitan/`, including its CMake file. Route shared UI, audio, networking and renderer requests through me with the caller, proposed interface and failing case. I assign one writer before either side edits.
- **One build queue.** Use this checkout and `build/windows-release/Release/` only. No worktrees, alternate releases or competing CMake, bake, shader or package jobs. I batch ready changes into one build, record the exact inputs and run focused tests against it. Freeze those inputs during the run. Other agents can prepare isolated work and review evidence. Never replace a running player's executable. Keep private traces, local profiles and test accounts out of artifacts for distribution.
- **One handoff per change.** Send the owner, changed paths, dependencies, observable result, negative case, commands, evidence and gaps. I track each item as queued, active, integrated, verified or blocked. A failure goes back to its owner with the smallest reproducer. Hold dependent changes, continue unrelated work, and retest consumers when a shared contract changes.
- **Independent review.** Use `birch_developer` for changes, `birch_researcher` for a specific unresolved decision and a fresh read-only `birch_reviewer` for the integrated diff and evidence. Rotate roles within the three slots. I resolve cross-file conflicts and keep sign-off separate from implementation.

## Dangerous Cavern 0.4.9

Treat the [15 open items](DANGEROUS_CAVERN_0_4_9.md) as the delivery checklist. Keep each open until its own evidence is recorded. Reproduce, correct and retest the reported defects. For the two regression checks, preserve a passing result or fix a failure. Cavern owns its rules and presentation in `games/dangerous_cavern/`.

| Assignment | Required result |
| --- | --- |
| D1 · Active buffs | Show compact icons, effect and time remaining. Check expiry and more than three concurrent effects against the current host limit. |
| D1 · Monster inspection | Middle-click opens stats below visible weapon details in both modes. Clear stale data on target change, occlusion, death and travel. The held panel currently has a solo-only hook. |
| D1 · Roles | Show Skipper as Skirmisher, Creelback as Defender, Shade as Harrier and Hart as Charger. Include a behavior clue and keep level and boss status separate. |
| D1 · Damage indicator | Verify readable feedback on real damage in solo and co-op. |
| D1 · Zoom | Compare the same distant landmark before, during and after zoom in each mode. |
| D2 → D4 · Disconnects | Correlate client, relay and host with temporary connection numbers. Record last snapshot age, first close, retries and outcome. Exclude identities, addresses and credentials. Exercise 3 s snapshot timeout, 10 s client retry and both sides of 15 s host grace. Fix reproduced faults and verify progress survives resume. |
| D3 · Footsteps | Restore audible grounded steps, check standing still and muted audio. |
| D3 · Fish | Keep fish in water at the reported timber bank through movement and reload. |
| D3 · Cooking | Clarify the steps, completion and **Pan fish** bag result. Verify trout conversion, full bag and retry without loss or duplication. |
| D3 · Town lights | Fix night light pop-in on approach and retreat with effects disabled. |
| D3 · Torch | Restore the peer's view of the held torch, flame and terrain light. Test each separately and after extinguishing. Inspect replicated state before changing the wire format. |
| D4 · Bat | Reproduce the stall by the hanging formations, fix it and verify normal movement resumes. |
| D4 · Hollow Hart | Compare model and contact regions by attack and pose. Correct mismatches and preserve near misses. |
| D2 → D4 · Level formula | Document per-level costs and cumulative thresholds. Test both sides of every boundary, saved XP and solo/shared awards at entry, Cathedral, Hart and clear. |
| D2 → D4 · Balance | Log starting levels, per-encounter XP, damage and room/boss times. Compare uninterrupted runs by party size and mob role before tuning. |

D1 owns `session_runtime.hpp`, `campaign_presentation.cpp`, `cavern_presentation.hpp` and `entity_hud.hpp`. D2 owns the campaign client, host, diagnostics, `services/dcaccounts/` relay and network tests. D3 takes `brook_skills.hpp`, `brook_visual.hpp`, `world.cpp` and the D1 presentation files. D4 takes `knockwater_*`, `progression.hpp` and the handed-off D2 files.

Run **Brook → Knockwater → Brook** solo and with two clients, including save/reload and a separate interrupted run. Build and run `dangerous_cavern_tests`. Include CTest cases `cavern_campaign_network`, `cavern_campaign_bootstrap`, `cavern_presentation_unity` and `net_package_b`, plus Go tests for changed services. The December 13 trace lacks XP and first-close evidence.

**Input timing is a separate engine check.** I own the shared Play versus Host Local comparison before and after the graphics work. D2 checks the [reproduced co-op ordering case](CAVERN_INPUT_TIMING.md) alongside the client tests. Keep changes to movement feel and presentation timing separate so we can attribute any improvement.

## Graphics and the in-game lab

Worker 1 owns [the renderer](../engine/src/render.cpp), `render.hpp`, shaders and `tests/render_tests.cpp`. The game supplies intended values. Resolve defaults → game → world or zone → temporary developer override on each view. Keep player comfort and quality limits independent. The weather sample controls the atmosphere. The renderer consumes that result once.

1. **G1** implements [surface styles](BIRCH_SURFACE_STYLE_RESEARCH.md) with saturation, dark and light warmth, and midtone lift. Current is `(1.10, 0, 0, 0)`. Freeze unchanged scenes before edits. Compare absent, neutral, reset and return-from-styled views byte for byte including alpha against those images on the same backend. For intentional HUD or lighting changes, compare identical updated content with effects off and reset. Require no extra passes or targets for untouched games. Probe depth and MSAA support immediately. Today's scene depth is discarded.
2. **G2** implements [optional effects](BIRCH_OPTIONAL_EFFECTS_RESEARCH.md) one at a time. Band direct lighting, share filter resources for bloom and soft blending, and draw the HUD after world effects. Check foreground clarity, emissives, water, odd resolutions, resize, resource failure and MSAA changes.
3. **G3** adds sun shadows with off-camera casters, moving sun, indoor lighting and BitTitan wall-run checks. Qualify distance blur and ink outlines against the G1 depth results. Verify real geometry edges and distance with haze off. Keep MSAA intact. If either effect cannot meet quality or cost targets, surface the decision before cutting scope. Never present an unsupported control as working.
4. **I build the developer-only lab** for the shared host. T1 connects it in BitTitan. Provide live toggles, sliders, Current comparison, reset, validated local profile save/load, FPS and GPU timing where available. Include Meadow, Lantern, Steel and the experimental preset of 100% shadows, 82% bloom, 0% soft blend, 66% distance blur, 56% ink and 44% banding. Show effective settings and unavailable effects. Keep all trials opt-in and gameplay preferences intact.

Before changing shaders, preserve the shipped baseline. The local CMake cache reports `BIRCH_GLSLANG-NOTFOUND` and `.tools/shader-16.6/glslang.exe` reports 16.6.0. I will explicitly configure the compiler, prove regeneration and validate the basic and `scene_world_lighting.frag.spv` paths, keep Metal in sync and verify copied shaders in every package. Compare five or more warmed runs per configuration on Vista flight, Cavern zone travel and BitTitan wall runs. Report first activation, p95/p99, worst frames, memory and GPU measurements separately from F6 CPU timings.

## Rainwatch Bend

Worker 3 owns the [solo world](RAINWATCH_BEND.md) and demo audio, [weather](BIRCH_WEATHER_RESEARCH.md), provider and packed forwarding, column exposure and focused tests. I wire the session to the native host. Keep weather independent of optional graphics so the storm works on Current. Extend the WorldWeather, WorldMenu, PackedWorld and column tests.

- **W1** builds the dry lookout, Bamboo Gap, Oxbow Landing, Creek Crossing and shelter. Use a distinct typed selection, shortcut **9** and `--rainwatch-bend`. Preserve 1–7 and reject conflicting flags. The former eighth world was retired during integration. Verify the complete pack matches the authored world and profile, without falling through to Hazardous Realm. Check both walks, shore exits, collision and hidden inventory, action bar and map.
- **W2** drives the existing cloud shapes, sky, sun, water, rain curtain, near drops, exposed-water ripples and sound from one fixed-tick sample evaluated at each position. Keep wind continuous across the repeat. Use post-edit resident blocker heights with matching tickets and revisions. Unknown exposure suppresses drops. Test high and transparent roofs, edits, eviction and late results.
- **W3** records a stationary cycle and walking pass. At **90 s** the jetty is wet and deck dry. At **120 s** outdoor rain is visible from under a dry roof. At **140 s** the jetty is clear and deck wet. Cross **240 s** without a snap. Verify 30/60/120 fps, pause, respawn, re-entry, muted sound and clean return to Hazardous Realm and Vista. Compare three warm runs per setting against the same static map at 450 and 8,192 m. Initial targets are ≤0.25 and ≤1 ms added weather CPU p95 respectively and ≤5% added p99 frame work. Record queues, bytes, stalls and audio drops.

## BitTitan audit and improvements

**T1** owns `games/bittitan/`, its replays and a current comparison fixture. Use the [feedback study](research/bittitan/README.md) to identify improvements against [0.7.1](../games/bittitan/README.md). Its 0.5.0 baseline predates separate cues, spatial incoming audio, zoom-scaled input and impact-timed confirmation. The old mixer fixture expects `discharge.wav`. Rebuild the comparison against the current assets.

| Audit | Improvement and decision |
| --- | --- |
| Sound | Compare current A with layered audio plus a short confirmation click C at equal loudness. Use B and D to isolate which change helps. Test ten shuffled hit/miss pairs, quiet and busy scenes, headphones and speakers. Require ≥9/10, no decline from A, a clear preference and no clipped, dropped or stale cues. Keep A if inconclusive. |
| Focus and movement | The current HUD draws the same center marks in both states. Trial one crisp, high-contrast red dot during focus. Check ≤1 px center error at 720p, 1080p and 1440p through motion, wall runs, reload and switching. Preserve the movement bracket and readable center with graphics enabled and disabled. |
| Rapid feedback and ownership | The nine-tick marker can stay fully opaque across consecutive hits. Trial a distinct pulse per confirmed outcome. Extend contact-tick checks to the pilot. Test two hits four ticks apart at 60 fps, a multi-tick frame and multiple Basin snapshots in one poll. Verify local attribution, zero false cues on rejected input, walls and duplicate plates, and no repeat on stale snapshots. |

Compare identical Sunspire and Gauntlet replays for unchanged movement, input scaling, ammunition, cadence, damage, scoring and contact timing. Run `--check`, `--playtest DIR`, `--playtest-small DIR`, five-client `--basin-check DIR` and the separate `bittitan_coop_acceptance` test. Record live Windows listening and play separately. Return a keep/change decision and before/after evidence for each row.

## One release decision

1. **Freeze one candidate.** I run the [Windows checks](DEVELOPMENT.md), including `py -3 scripts/check.py --gpu`, explicit `birch_world_packs` and Windows-only `bittitan` builds, Fabric validation and live controls, focused game checks and the combined routes above. Match the revision, toolchain, settings, hardware, hashes and commands to the evidence. Verify Metal separately and label unrun platform checks.
2. **Qualify each payload.** [Birch Demo and Fabric](PACKAGING.md) use `scripts/package.py` with Rainwatch explicitly required. [Cavern](DANGEROUS_CAVERNS_DEPLOYMENT.md) needs matched client, private host, account helper, report schema and pack revisions. Test previous saves and version mismatch on isolated copies. BitTitan is excluded from the default install. Add a separate Windows staging check for its executable, `bittitan-foundry-assets` and notices. Inspect licenses, hashes and contents. Extract and boot each game from an unrelated directory with no development lookup. A version query alone cannot verify assets.
3. **Review together.** A fresh reviewer checks the diff, failed and disabled paths, the 15 Cavern dispositions, BitTitan comparisons, Rainwatch cycle and graphics baselines. Block on lost state, false confirmations, stale data, changed defaults, missing release assets or unverified consequential claims. Report any proposed scope cuts, remaining risks and rollback steps to John. Keep previous packages and compatible private save backups. Publication and live server changes require a separate release decision.
