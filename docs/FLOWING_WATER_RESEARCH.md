# Birch flowing water: current limits and next engine slice

This is a research note, not an engine change. The opening cavern uses native Birch water for its wetted cells, surface meshes, depth queries, current flecks, and flow audio. Its scene owns the source, rock beds and receiving pool. Optional spray is visible only at a wetted landing.

## 1. Read the current implementation and stress its assumptions

- The provider exposes a single optional source and classifies cells as blocked, flowable, or receiving water. `LiquidFlow` visits at most 12 frontier entries every 12 fixed ticks (10 update batches per second at the 120 Hz world tick), prefers down, and permits 24 horizontal steps between drops. New wet cells are capped at 2,048. It is a deterministic, bounded connectivity fill with one constant exposed-cell height, not a pressure or volume simulation. There is no inverse operation that removes wet cells when feed or terrain changes. The receiving pool terminates the incoming path; its water level is not changed.
- The runtime currently rejects terrain edits inside the flow domain and in the bed underneath it. It keys flow off the immutable provider, not the edited snapshot. Removing the edit guard alone would therefore produce stale water and wrong queries. See `engine/src/liquid_flow.hpp`, `engine/src/column_edits.inl`, and `engine/src/world_play.cpp`.
- One vertical cave-specific failure mode: the current flowing-water surface query climbs connected wet cells straight upward, so a thin falling curtain can report the entire column as potential swim depth. Normal movement enters swim around 0.92 m. Wet contact, immersion and local pooled depth should not be conflated. Test it next to a same-depth pond, not by changing the global swim threshold.
- Current native flecks trace one parent-chain route through the fill graph. This is good enough for one stream, but can't represent all branches. The liquid renderer currently knows wet volume and normal, not local flow direction, so a flowing opaque-looking face can look stationary even when a few flecks move. Surface animation and actual flow occupancy are separate problems.

## 2. Compare useful precedents

| Reference | What it proves | What not to copy |
| --- | --- | --- |
| [Luanti liquid node contract](https://api.luanti.org/definition-tables/) and [server liquid update](https://github.com/luanti-org/luanti/blob/master/src/servermap.cpp) | Discrete, source-fed water is useful in voxel games. It can give things like range, drain on loss of feed, and movement behavior explicit contracts without a global fluid solve. | Renewal and bounded spread are game policies, not conservation. Don't model pool-level rise or finite-volume locks by running a reachability fill twice. |
| [Vlachos, Water Flow in Portal 2](https://www.advances.realtimerendering.com/s2010/index.html) | Direction-driven shading can make a relatively simple surface visually flow. The cheap route for Birch is direction data from actual wet cells, with the shader animating normal/foam detail. | An authored flow texture does not determine whether a player is wet or whether a sluice actually moved water. |
| [Chentanez and Müller, Real-Time Simulation of Large Bodies of Water with Small Scale Details](https://matthias-research.github.io/pages/publications/hfFluid.pdf) | A shallow-water surface plus localized splash/spray is a tractable way to represent large bodies and details with different costs. | One height per horizontal location cannot describe stacked tunnels or an overhanging waterfall. Use height fields only in explicitly suitable basins if that fidelity is needed. |

## 3. Recommend a narrow first engine change

1. **Expose one committed liquid sample.** Give movement, breath, rendering, audio and surface queries a shared snapshot with local fill, supported vs. falling state, and flow direction. A wall curtain can splash the player without being a swimming column. Keep pond depth, wading and swimming behavior compatible. Use the fall and pool side by side as the first fixed fixture.
2. **Use that sample visibly.** Animate the same water mesh with direction and short foam at actual contacts; use ambient audio and optional emission independently. Goal: see movement on the long facing fall without needing debug particles, and see the pool bank neither leak nor show hanging liquid sides. Avoid reintroducing separate game-authored waterfall volumes.
3. **Make terrain interaction a separate change.** Add local, deterministic re-evaluation after a committed topology change; reversible source/gate changes withdraw disconnected flow. Publish one revision to queries and mesh, including unloaded-column seams, instead of allowing stale results. Start with source-fed reachability/levels if the game only asks “wet or dry”; use finite-capacity sources, sinks, and a mass ledger if the game wants a meaningful amount or height to move between basins.

Suggested first benchmark: the tall cavern drop plus an ordinary shallow stream using identical runtime settings on Windows. Record actual touched cells, mesh bytes/uploads, work per tick and p95/p99 frame cost; report exhausted budgets explicitly. Test that a falling sheet wets without triggering pool-swim, an actual pool still supports swim, flow resumes across streamed neighbors, and a closed/open/reclosed dam in the next slice rebases wetness and renders the same coast. For finite water, test conservation with sources and drains accounted for. Do not start with a GPU or whole-world solver rewrite.

## Opening capture and checks

The Windows opening build settled at 458 native wet cells and zero pending
frontier entries in both the overlook and bank captures. It reached the
existing rock-bounded basin. The headless world test verified wet cells in both
drops and on their ledges, a genuine liquid-depth result at the mouth, no
liquid at the mushroom bank, and moving flecks from the stock renderer. The
ordinary motor also walked the same approved route. No engine code was edited.

The independent channel-graph reproduction found 32 vertically connected
wet cells in the first fall. That is roughly 10.5 m of potential reported
depth for a thin curtain under the current upward-column query, not a verified
10.5 m-deep pool. Add an exact native movement regression before changing the
engine's immersion contract.

For a finite-volume prototype, keep a residual/flux remainder policy visible.
A separate eight-cell integer experiment conserved 512 units when a gate opened
but stranded 28 units at the drain with naive half-difference truncation.
A budget or rounding policy must not delete or strand water invisibly.
This experiment illustrates a risk, not a feature or measurement of Birch.
