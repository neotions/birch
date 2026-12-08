# PR #7 review and wiki audit

> Historical PR review; not a current defect inventory. See [0.5.6.1 review summary](../docs/RELEASE_0_5_6_1.md#independent-review).

Scope: static source review of [PR #7](https://github.com/neotions/birch/pull/7) at `9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f`, compared with `ec353ca58d1237ed71796ad5cf8322d91ba746da`. The PR reports 25 passing Windows Release tests and native/Wasm checks. No hosted Actions result or combined commit status was visible at review time. This is not a substitute for a fresh Windows run.

## Findings

1. **P2: Camera presentation affects the authoritative interaction ray.** [WorldPlay](https://github.com/neotions/birch/blob/9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f/engine/src/world_play.cpp#L141-L154) uses the animated eye for hover and watering after adding stair easing, sprint bob and landing dip. At the edge of a target, identical movement/input can pick a different plant if the camera effects are tuned. Use one stable interaction origin for hover and activation, or document and test an explicit alternative invariant. Keep the bob in rendering.
2. **P2: Browser resolution can claim a size the GPU did not allocate.** [Settings](https://github.com/neotions/birch/blob/9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f/web/play.js#L29-L34) accept up to 8,192 on each axis, and [the renderer](https://github.com/neotions/birch/blob/9ef6bb89d91c62fa073ff2eb0dfbd960edab3e2f/web/graphics.js#L115-L122) uses requested dimensions. An 8,192-square RGBA8 surface is 256 MiB before depth or AA. Query viewport/device caps, apply a pixel ceiling, read actual drawing-buffer dimensions, and report what was achieved. Test a constrained fixture. Do not approve on a desktop-only report.
3. **P3: Trace and documentation can lead to a false comparison.** The native frame interval on row n precedes that row’s commit. Match commit[n] with frame[n+1], then check draw/pacing waits separately. Earlier replay counters could carry eviction/return forward between passes and clamp elapsed contributions at 100 ms. Require independent markers and tick counts per pass for a cold/warm comparison.

**Keep:** immutable seeded realm data, bounded common workers, engine-thread ownership of GPU/Jolt adoption, separate Fabric entry point, and per-tick uphill test. Recommendations are issues to resolve or verify, not claims that this branch fixes runtime.

## Wiki audit

- The repository’s versioned `wiki/` is the source for this audit. The standalone GitHub /wiki target did not expose a separate enabled wiki during review.
- Home now links architecture, priority research, and this audit. Use relative links to source in the current revision; use immutable commit links only for historical evidence.
- Date and label baselines. The native design document’s old 1,024 extent, single-column Mini, and 2/4/5 example radii are historical planning, not current runtime settings. Runtime at this review uses 1/2/3 and 64-cell columns, with four spawn columns in Mini. XTREME’s separate stress workload is not the authored Peaceful Realm and should not be used as performance proof for it.
- The next review should reconcile launcher instructions, supported capabilities and exact test/replay receipts with implementation. Do not copy forward a passing check from another revision.
