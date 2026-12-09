# Birch 0.5.7.1: audit remediation, round two

Local review candidate. No public tag, source push, or prerelease.

## Changed

- **F-04, distant terrain seams:** retain immutable exact exterior samples for each
  exposed side of a resident detail column. Rebuild against the coarse patch's
  current rendered endpoints, including after a same-coordinate LOD replacement.
  Do not draw a seam between two detailed neighbors. Evict all of a detail
  column's profiles when it retires. The cache has at most four profiles per
  resident detail column and cannot outlive its mounted provider. No new worker,
  pack format, collision rule, or GPU budget.
- **F-08, GPU test selection:** `render_lighting` now has the same `gpu` label as the
  other GPU tests. No broad warning-policy or sanitizer changes.
- **F-10, diagnostic attribution:** Lab, Hazardous, Dangerous, and Tideglass
  traces now carry distinct mode IDs. New suffix columns `distant_patch_ms`
  and `distant_bridge_ms` split patch update (including any upload) from bridge
  sampling and assembly. Both are nested in `distant_lod_ms`; don't add them
  again when totaling the frame. The enclosing phase also includes appending
  bridge geometry to the draw list.

## Local evidence

- Rebuilt the Windows Release terrain and player regression targets.
  All 12 `DistantTerrain` tests and 4 `WorldMapObjectives` tests passed.
- The new synthetic-provider regression exercises an exact-edge miss, adjacent
  detail promotion, retreat, replacement of a fine patch at the same key with
  its coarse variant, and release/resampling after detail eviction.
- CTest lists four tests under the `gpu` label, including `render_lighting`.
  This verifies selection, not execution.
- Linked the native launcher and verified its `0.5.7.1-alpha` version. The
  packed Laboratory also booted offscreen; its CSV rows use `laboratory`
  and contain the same number of fields as the header.

### Matched Windows Vista benchmark

The [Phase 1 route](RELEASE_0_5_7.md#local-windows-evidence) was run again with
the map visible, Vulkan, 4x MSAA, Ultra terrain, 16 workers, and 8,192 m draw
distance. Both samples ended at tick 1080, pose (751.500, 112.347, 975.627 m),
with zero collision stalls. Numbers below are from ready frames only.

| Main-thread metric | Phase 1 | 0.5.7.1 |
| --- | ---: | ---: |
| Maximum distant LOD | 52.572 ms | 1.974 ms |
| Distant LOD p99 | 2.412 ms | 1.532 ms |
| Maximum frame work | 57.957 ms | 13.407 ms |
| Frame work p99 | 13.087 ms | 12.427 ms |

The new split measured 0.339 ms maximum for patch update and 1.485 ms for
bridge sampling and assembly. This is one matched offscreen run per version,
not a guarantee of live frame pacing or a measure of GPU execution.

### Release-to-use item actions

An authored item can opt in with `WorldItemDefinition::releasePrimary`.
Send a primary `ItemInputPhase::press` to start the windup, then send
`release` for the same item with the current aim. A release before
`castTicks` cancels; a fully drawn action can wait indefinitely for release.
Stowing, death, or cancelling capture clears the pending action. Only a
successful commit emits the normal `ItemUsed` fact. Discrete activation and
hold-to-repeat do not stand in for a release.

Birch Demo uses this for the bow's 400 ms draw. The wand remains a timed
cast with hold-to-repeat and is tuned to 333.3 ms (40 ticks), 12 base damage, and
27.5 m/s bolt speed. The held crystal brightens through the cast and fades
over 200 ms. The bolt body, halo, and light use the same snapshot and fade
in together once clear of the camera; collision still starts at the original
position. These changes followed the Vista measurements.

## Re-review checklist

| Finding | State |
| --- | --- |
| F-01 packaging provenance and stale shader check | Fixed and verified on the 0.5.6.2 Windows baseline; full current archive not certified. |
| F-02 baseline and formatting | Baseline consolidated locally; unrelated formatter backlog and old worktrees intentionally untouched. |
| F-03 minimap hitch | Fixed in [0.5.7 Phase 1](RELEASE_0_5_7.md); preserve the visible map and objective markers. |
| F-04 distant seam hitch | Cache, lifecycle regression, and matched native benchmark ready for re-review. |
| F-05 upload fence stalls and GPU accounting | Open. The upload ring and CPU-size reservation did not change. |
| F-06 and F-07 demo policy in engine / host size | Open, separate incremental migrations. No world-specific code added to the engine in this patch. |
| F-08 tooling | GPU label fixed. Compiler-warning, sanitizer, and Debug-validation proposals remain open. |
| F-09 readability | No drive-by formatting or broad host refactor. |
| F-10 documentation and tracing | Current trace modes and split timers added; historical counters annotated. |

Tideglass gameplay verification remains separate. Four tests in the earlier
Tideglass candidate failed (rune inspection, torch pickup, and two glider checks).
Don't use this audit fix to certify that demo or publish a package.
