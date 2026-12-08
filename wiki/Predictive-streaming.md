# Predictive chunk streaming

> Proposed policy. Fixed square prefetch remains the current baseline; use [current streaming behavior](World-generation-and-streaming.md) to orient first.

This is an open design, not runtime behavior. The starting proposal was recorded in [the December design note](https://github.com/neotions/birch/blob/e59f1860a4b61669918a127326fe0716f3997d9c/docs/NATIVE_WORLD_DESIGN.md#follow-up-experiment-predictive-chunk-streaming).


**Status: proposed, not implemented.** Current Birch already starts work beyond the play-ready radius. The streamer builds a square of desired columns around the observer, requests play-ready work before prefetch work, and sorts by distance and coordinate. It does not use movement direction or an expected destination. The runtime already separates background construction from engine-thread publication and collider installation. The new idea is to improve what gets into that pipeline early, not to replace the pipeline. See [the current scheduling policy](../engine/src/chunk_streamer.cpp) and [column runtime](../engine/src/column_runtime.cpp).

### Start with velocity, not quests

1. Keep the existing near-first order for required work. Within the existing prefetch ring, give a bounded bonus to columns that intersect a short forward projection of recent horizontal player movement. Use movement, not camera aim. A stationary player, weak signal, or sudden turn should fall back to current distance ordering. Stable coordinate tie-breaks keep the policy testable.
2. Choose the look-ahead horizon from observed request-to-collision-ready time and sprint speed, then clamp it. Start by reordering existing demand, with no new resident columns or memory cap. Only experiment with a small number of additional speculative columns if the reorder alone is demonstrably too late.
3. Later, test road or waypoint hints separately. A known quest destination can raise confidence in one branch of a fork, but is not an instruction to load the whole route. Blend the hint with physical motion; let it lose quickly when the player takes another road. Do not tie prediction to simulation correctness or game progression.

### Open design question: game-facing cache hints

A game built on Birch might submit advisory cache or prefetch hints at meaningful gameplay moments. A quest can suggest the next area, a scripted traversal can suggest a corridor, or a transition can suggest a destination. The engine owns scheduling, residency, eviction, and budgets; game code signals likely demand rather than commanding a load or pinning contents. Under pressure a hint may be ignored, and removing one must not change gameplay correctness. A target region, optional direction, confidence, and expiry are examples to explore, not an API contract. Do not choose vector versus region versus route, expose a global cache-control API, or implement it yet. Try the small terrain experiment first; generalize only if another real engine subsystem needs the same contract.

### Correctness and budget

- Keep policy in the scheduler. Feed it a small snapshot of movement and optional route hints; do not leak quest logic into the world generator, renderer, or Jolt. Worker jobs still use the same deterministic build steps and return owned results. The resulting terrain must match regardless of what was predicted.
- Speculation must not delay genuinely urgent work. Keep bounded pending bytes and admission slots, preserve collision-ready movement gating, and limit engine-thread adoption per frame. If adding extra speculative jobs, reserve capacity for newly urgent work, and drop queued low-confidence work on turns and teleports. Let already-running work finish or use cooperative cancellation at safe boundaries; reject stale results by ticket before adoption. Count abandoned work rather than hiding it.
- Budget worker work and adoption separately. If construction finishes on time but engine-thread upload, collider installation, or retirement is causing spikes, fix that bottleneck instead of adding more prefetch.

### Prove it helps

- Put the policy behind a development toggle and compare it off versus on with the same Windows GPU, build settings, seed, render distance, and input trace. Include a straight sprint, an Ember Ridge circuit, an unexpected fork or U-turn, a diagonal column corner, and a teleport or reset. Compare cold runs separately from repeat runs. Check each run's simulated ticks and actual eviction/return markers so a replay cannot appear faster by doing less.
- Track request-to-collision-ready latency, collision stalls, p95/p99, worst frame time, and counts above one and two target frame intervals. Also record peak process RAM, GPU residency, and speculative bytes/builds that were used, late, or discarded. Split commit time into collection/retire, collision installation, upload submission, and publication. CPU upload submission is not GPU execution. In the current native CSV, align a commit on row n with the subsequent frame interval on row n+1; it can also include draw, pacing wait, and other work.
- Add targeted GoogleTests for fallback at rest, directional ranking, an abrupt reversal, budget saturation, and stale results after reset. Accept the change only if it improves readiness or measured hitches without adding stalls, weakening collision correctness, or breaking the memory and frame budgets. Leave route or quest hints out unless the simple version earns its keep. No map-size or content changes belong in this experiment.

## Verify where the hint would take effect

Current candidate priority selects the next admission. Workers still dequeue the oldest live ticket; reprioritizing admission does not reorder already-ticketed work. Pending capacity includes completed results waiting for adoption. Instrument eligibility-to-worker-start before changing either queue. On the wrong-turn case, count both wasted work and any extra latency to the newly required column. Keep the engine-owned budgets even for explicit game hints.
