# Birch 0.3.4-alpha proposal: A world you can hear

**Status:** Approved design. See [0.3.4 release notes](RELEASE_0_3_4.md) for the implementation and controls.  
**Sequence:** 0.3.3 establishes clouds and world time; 0.3.4 introduces sound; 0.3.5 improves the first mix and ships *Anatomy of a Birch Frame* alongside the release.

## The engine argument

**The world is not a backdrop for the player. Sound is another way into the same world.** The loon dives whether you stop to watch or not. You can hear a call from that loon, but the game should not spawn a call across the pond just because it thinks you need entertainment. A change in sound should usually tell you something true about the place: your feet found wood, a shallow run became a drop, or your head crossed the waterline. We can make those moments more beautiful than a literal recording without inventing a second version of what happened.

0.3 is engine and game work, expressed through a world that has more going on in it. The pond is the test of the architecture, not an exception to it. This is a good release if a person wants to go see what the loon is doing *and* we can trace any sound they heard back to the source that caused it.

| Principle | Consequence in 0.3.4 | What would prove we got it wrong? |
| --- | --- | --- |
| **One world, many views.** Rendering, audio and later networking do not own separate world truths. | The same water query establishes submersion. The same flow data that drives the visible flecks can describe a creek accent. The renderer is not the authority for either. | A creek changes sound as its render LOD swaps, or smoke-testing with audio disabled changes simulation outcomes. |
| **An entity is its identity and capabilities, not its effects.** | A loon is not an audio object. Audio follows its entity identity while there is a source to follow. A sound voice is a temporary playback resource. Extended features like the creek use stable region or segment keys; do not turn its cells into thousands of fake animals or speakers. | The animal has an audio-only shadow state, the wrong reused entity inherits a voice, or a fish gains a noise merely because it has a model. |
| **Shared systems, authored differences.** | Park the gameplay meanings in authored content, with native C++ validating definitions and owning hot execution. Different worlds populate the same vocabulary of contact, liquid transition, region and entity cues. Mini may be quiet because it lacks the pond, not because it runs a different mixer. | Adding another material or habitat requires a new world branch, a new engine code path, or Lua invoked per voice or per sample. |
| **Use available hardware to buy quality, not nondeterminism.** | Parallelize independent asset prep and analysis on CPU workers when useful; reserve timely work for the audio device. Scale cached sounds and mixed voices with actual demand and measured headroom. The world cannot wait for audio, and the audio callback cannot wait for terrain. | The creek stutters whenever terrain saturates the workers, or a muted build changes movement or creature behavior. |
| **Make it inspectable.** | A debug view can explain source identity, cue, material or flow cause, simulation tick, selected voice, and why another voice was dropped. Inspect the real values, not labels maintained independently. | The only way to know why gravel sounded like wood is to guess by ear. |

Here is the reuse test I want: add a second wood-like surface or a second wet habitat **as content**, without changing movement or mixer code. Then play Mini and Peaceful Realm and show that both use the same contact logic. The abstractions should earn their place in this short walk before we generalize them.

## What success sounds like

Walk out of the Cove house, find the creek by ear, then turn toward a loon call you happened to catch. Dive into Birch Pond and hear the space change. A player should be able to recognize the four materials underfoot and distinguish rapids from shore lap without looking. At rest, the sound should have enough quiet that a rare event matters.

The loon already makes the pond worth revisiting. Preserve its dive schedule and animal behavior; do not make it call to announce the player, or on every surface. Keep the approved 0.3.2 movement tuning, glass, and grass unchanged. Use the same audio system in every world. Whether it has a creek, a pond, or a loon comes from world data, not a realm-specific audio branch.

## Playable scope

| Cue | Where it comes from | What the first pass must do |
| --- | --- | --- |
| Wood, gravel, grass and wet steps | Supporting world material and grounded travel distance | Pick distinct variations; cadence follows real travel. No footsteps in place, airborne, or while pushing a wall. Distinguish a landing from a footstep. |
| Creek flow and drops | Stable stretches derived from existing flow data | A few audible segments and localized drop accents. Fade relevance smoothly; no emitter per voxel and no loop resets at chunk seams. |
| Pond shore and splash | Shore zone, water-contact and head-submersion transitions | Gentle lap distinct from the creek, restrained splash, and a smooth submerged mix. UI stays dry and readable. |
| Loon | Actual surfaced entity location and a separate presentation cooldown | One rare positional call at a time. Audition a call offline and use a debug trigger for verification without changing normal behavior. |

Include Master, Effects, and Ambience controls and a usable mono mix. Keep a UI bus isolated from underwater processing. No score, procedural music system, full acoustic propagation, weather-driven remix, blanket animal chatter, or 0.4 breath/hazard mechanics. Start with stereo spatialization; test HRTF later only if an A/B makes the game easier or nicer to listen to.

## Proposed system

Use [miniaudio](https://miniaud.io/docs/manual/) behind a small native C++ interface. Pin a reviewed version and record its [license](https://github.com/mackron/miniaudio/blob/master/LICENSE) before vendoring. Use one playback device; leave SDL3 handling the app. A no-device adapter should render the identical mix path into PCM for tests. A no-audio fallback should still start the game if the device or asset pack is unavailable. Defer browser playback to a Web Audio adapter; keep event IDs and parameters independent of the native backend, and verify the current web build still works without native dependencies.

```mermaid
flowchart LR
    S["World: fixed tick and resident data"] -->|Contact and immersion facts| Q["Bounded cue stream"]
    E["World: entity and flow state"] -->|Position and intensity| C["Audio control"]
    Q --> C
    A["Validated cue and asset definitions"] --> C
    C -->|Voice commands and ramp targets| M["Device callback: mix"]
    M --> D["Windows playback"]
    M -.-> T["No-device capture for tests"]
```

- **Simulation owns facts.** A contact or water transition can emit a tick-stamped cue request. Use shared World movement and resident material/water queries, not graphics tint, raw keys, frame rate or realm name. Optional audio must not change world behavior or consume the shared gameplay random stream.
- **Audio control owns presentation.** Decodes and caches prepared assets outside the callback, maps cues to variants, chooses local water stretches and voices, manages stable ambient IDs and ramp targets, and retains/times loop cursors where appropriate. Use a deterministic or seeded shuffle bag for reproducibility; keep audible pitch variation restrained. Clear or ramp out realm-owned voices on return to menu. A no-longer-resident mesh does not on its own stop a water voice.
- **The callback owns the mix deadline.** Use bounded preallocated commands or mailboxes with observability for drops/control lag; don't decode, allocate in Birch's callback path, log, query Jolt, or wait for the chunk pool. Meter via counters collected off the callback. Start at 48 kHz and 32 physical voices as a tuning point, not a hard quality limit. A 256-frame block is 5.33 ms of audio; 512 is 10.67 ms. Neither number is measured system latency. Query actual device format, callback frames and underrun reporting rather than assuming them.
- **Verify space before artistry.** Off-device mono at world +X must lean right at yaw 0 and left at 180; at 90 it should center. The current Birch and miniaudio forward-axis conventions differ; validate the actual integration and convert position, forward, and velocity consistently. Localized voices use mono; diffuse room and water beds can retain stereo width. Measure mono fold-down and check sensible attenuation over actual meter distances.

## The boundary we should keep

There are two kinds of information crossing from the world, and they should not share a failure mode:

- **A one-shot fact** is an ordered occurrence: a step, landing, or crossing the water surface. Give it the session generation, tick, and a stable tie-breaker within the tick; include a resolved material, pose or valid source identity as needed. If two ticks run before one rendered frame, each legitimate cue still exists once. If there is no tick, do not invent a cue. Audibility and gain don't enter the simulation state.
- **A continuous observation** is a small latest-value snapshot: listener transform/medium and relevant source locations or flow parameters. Coalesce superseded values and ramp them on the audio side. The audio device doesn't traverse the game world or hold entity pointers. Starting a fresh world creates a new session generation; reject stale commands and fade departing voices. A loop's virtual cursor lives on the audio side, separate from any render mesh.

Keep pools and queues measurable. Under saturation, deprioritize redundant distant ambience first; protect nearby state changes and meter the number and age of discarded events. If late footfalls would play in a burst, drop the stale presentation events rather than delay the player or play the wrong rhythm. A device loss or empty asset pack falls back to silence with one clear diagnostic. A missing resident material is unknown, not an instruction to play a default grass step; a temporarily unavailable continuous source should fade, not turn into a hard on/off edge.

The target for repeatability is **equal authoritative outcomes for the same replay with audio enabled, disabled, and unavailable**; compare gameplay tick/state checkpoints and cue ordering in a no-device fixture where appropriate. Exact live PCM is not part of deterministic game state. The device owns its sample clock and the renderer owns presentation timing; neither paces simulation. This also leaves 0.6 room to decide which events are authoritative or predicted without treating device voices as network state. No multiplayer API is needed now.

### Decisions worth stopping for

Implement the thin adapter and one content-driven vertical slice first. Stop and ask before expanding the scope to a general-purpose engine event bus, moving simulation ownership to the app or audio backend, requiring a new always-on scheduling system, or accepting dependency/distribution terms that make the open checkout or web build harder to maintain. A different audio mix or asset is a tuning choice; a dependency direction or a change in gameplay authority is not.

## Recordings and rights

Start with about 6–8 distinct contacts per surface, separate shallow-water steps and entry hits, and a small ambience pack. Audition and level-match the references; the candidates below are **not selected, imported, or tested**.

- The [U.S. Fish & Wildlife Service loon candidate](https://commons.wikimedia.org/wiki/File:Loons.ogg) is listed as U.S. public domain. Audition the longer notes around 0:08 against the [Loon Preservation Committee call guide](https://loon.org/the-call-of-the-loon/); choose a clean, plausible call only if it serves the scene. Do not ship the full sequence as a repeating ambience loop.
- [Close rapids, Freesound 349066](https://freesound.org/people/Yoyodaman234/sounds/349066/) and [gentle lake lap, Freesound 568819](https://freesound.org/people/TRP/sounds/568819/) are listed CC0. Try a mono accent at the creek drop and a low-level stereo pond bed. Check clips for foreground distractions and loop seams.
- Keep a manifest of original URL, author, license basis, date checked, edits, attribution, and redistribution terms. Convert chosen clips to a native decoded-ready format intentionally; miniaudio's built-in decoders do not include Ogg Vorbis. WAV is a clean first-pass format. No asset is required just because a prototype mentions it.

## Milestones and acceptance

1. **Make one step sound right.** Open the canonical Windows Release build, play wood and grass from real contacts, verify no repeats at idle or against a wall, and run the stereo fixture and no-device fallback. Use the proper source material at stair edges and at meaningful boundaries. Check controller input later through the same movement path, not a second audio system.
2. **Make the pond route work.** Run house → Crossroads → creek drop → pond → dive → surface → main menu. Mark the route in existing World trace output; add audio-specific telemetry beside it rather than embedding private machine paths or large samples in shipping output. Verify waterline hysteresis, smooth ramps, no stale loops after switching worlds, and a centered UI signal unaffected by the submerged mix. Check the loon placement deliberately once and leave normal cadence alone.
3. **Do a listening and performance pass.** A/B level-matched on headphones, small speakers and mono. Stand on shore quietly for two minutes. A listener must be able to locate the creek and distinguish it from the pond, without the loop seams or call rhythm giving themselves away. Check output switching/device recovery on Windows, stress chunk streaming and record time per callback p50/p95/p99/max, actual deadline ratio, available dropout/underrun indicators, queue overflow, active versus mixed voices, and decoded memory. Make the audio device quiet or absent and confirm the game still runs.
4. **Save the 0.3.4 baseline before tweaking.** Use a fixed build identifier, same device, same resolution/present mode, same camera path and settings, and record a warm steady view and a repeatable streaming route with audio on and genuinely disabled. A muted slider is not an audio-off performance control. Check for clipping and repeated discontinuities in captured PCM. Where the backend exposes no trustworthy xrun count, report that limitation and the observed dropout test instead of claiming zero.

## How we know it's Birch, not just audio that plays

Use two comparisons: **identical replay with mixer operating vs. truly disabled** to measure the costs and impact on the game, and **level-matched recorded A/B** to judge the mix. The former cannot tell you whether the pond sounds beautiful. The latter cannot prove the callback met its deadlines. Keep render frame interval, simulation tick time, streaming latency, callback work/deadline, and event-to-mix delay separate. Preserve raw traces with build/settings identifiers and report median, tails, and worst observed samples for sufficiently long warm and streaming runs, not just an average. Don't claim measured end-to-end sound or display latency from a callback or CPU interval.

**Release gate:** on the usual Windows Release build, the pond walk sounds coherent on headphones and speakers; audio does not change the gameplay replay; the measured stress run has no unexplained stalls correlated with audio or audible dropouts; the source/voice diagnostics explain a deliberately overloaded case. Don't promote an arbitrary voice count or zero unavailable metrics to a promise. Save a known 0.3.4 baseline and use it to decide what 0.3.5 should actually fix. This is the audio example for the frame paper, not the subject of the entire paper.

## Hand-off into 0.3.5

0.3.5 is the polish pass: prioritize measured glitches, the least convincing sounds on the pond route, and any verified frame pacing cost. Compare with the 0.3.4 baseline under matched conditions. Ship the paper alongside 0.3.5, not as an audio changelog. Audio is a useful example of an asynchronous system interacting with a frame without being driven by each frame. See [Anatomy of a Birch Frame](ANATOMY_OF_A_BIRCH_FRAME.md) for the evidence plan.
