# Anatomy of a Birch Frame

**John St Hilaire and GPT-6.2 Astra**

*Working manuscript for Birch 0.3.5. The frame walk below is grounded in the local native source during 0.3.3 development. The historical example is measured. The 0.3.4 sound system, the 0.3.5 fixes, and their comparison have **not** been measured or published. Recheck the implementation against the final release before publication.*

## What happened during those 18 milliseconds?

Frame 3633 in an early Peaceful Realm replay took **18.061 milliseconds** between samples. The preceding interval was **6.135 ms**. Both rows report 35 resident columns, zero pending jobs, zero collision stalls, and a terrain commit time of just 0.002 ms. What made the long interval three times as long?

That trace cannot tell us. This is a better starting point for understanding Birch than an average FPS counter. A frame number labels the meeting of several clocks, not one parcel of work that travels from a keypress to a pixel. The player can advance two simulation ticks, the renderer can draw geometry built hundreds of frames ago, and the GPU can still be processing an earlier submission. Let's follow the view from the bank of Birch Pond, keeping those clocks separate.

## A frame begins with something that happened last frame

The desktop picker and the playable worlds use the native C++ application. Select Peaceful Realm and the app constructs a world session; the renderer outlives that session. Mini, Mountain Vista and XTREME have different world definitions, not four timing models. Fabric is a separate fixture; the WebAssembly adapter has a different presentation path. Neither is a source of Windows GPU timings.

In [the World loop](../app/world_main.cpp), SDL events are polled, then a monotonic clock is sampled. The difference from the previous sample is `frame_ms`. From this line *forward*, the app pumps terrain, advances simulation if ready, builds draw data, and submits the frame. Consequently row N's interval spans work after sample N−1, optional frame limiting, and input polling up to sample N. The counts and `commit_ms` on row N describe state later in iteration N. Reading them side by side is useful; summing them or attributing a hitch to the same row is not. The submit is not a measurement of when the display scanned out a pixel.

```mermaid
sequenceDiagram
    participant M as Main thread (SDL)
    participant W as Column workers
    participant S as World and physics
    participant G as GPU queue
    M->>M: Poll events; sample clock N
    W-->>M: Completed products, if available
    M->>M: Budget terrain adoption; dispatch work
    M-->>W: Requests needed by current observer
    M->>S: Zero or more fixed ticks
    S-->>M: Pose, entity state, next terrain demand
    M->>M: Build view, draw lists and HUD; record CSV row N
    M->>G: Submit render commands for N
    Note over G: Execution is asynchronous
    M->>M: Optional pacing; next poll and sample N+1
```

### The player does not move one frame at a time

[WorldPlay](../engine/src/world_play.cpp) advances in fixed steps: in the inspected source the rate is **120 ticks/s**, or **8.333… ms of simulated time per tick**. This is a source constant, not a measured CPU cost. The ordinary live loop caps the elapsed contribution at 0.1 s before accumulating it. Not-ready, paused, and special capture paths do not represent normal walking. The authored tour also changes the simulation rate; do not pool tour data with real-time play.

At the pond, a tick can inspect a use target, advance the liquid frontier on its scheduled tick, query immersion, run the Jolt-backed character motor subject to the resident-collision guard, update the player's entity and camera, and move the terrain observer. The live water simulation is serviced every **12 ticks** here, nominally **10 times per simulated second**. That does not mean that the surface is only drawn ten times per second. Nor does “everything is an entity” mean every blade or plant runs its own full update on every displayed frame. A plant's identity, its visual representation, and the lifetime of its resident column are different things. See [project direction](PROJECT_DIRECTION.md) and [World camera/movement](../engine/include/birch/world_play.hpp).

### The terrain in front of you had to arrive earlier

[ChunkStreamer](../engine/src/chunk_streamer.cpp) decides what is wanted around an observer. [ColumnRuntime](../engine/src/column_runtime.cpp) gives workers requests; a worker can generate data and pack opaque and translucent triangles without taking ownership of the GPU or the live physics world. Once the player has moved on, a finished result can already be stale. The main-thread pump collects ready work, handles stale and retiring work, promotes collision and publishes staged visual data under time, upload-byte, and collider-change budgets. Dispatch follows; the recorded commit timer ends *before* dispatch. The pump is not equivalent to the entire streaming pipeline.

The distinction is visible at the player's feet: **a surface can be drawn before the nearby collision data are ready to support a move**. A guard can delay motion rather than trust absent geometry. Farther away, [DistantTerrain](../engine/src/distant_terrain.cpp) supplies visual patches; the main loop updates distant coverage and adds transition geometry separately from the near-column pump. A single “render distance” or “streaming ms” cannot describe all three of near appearance, far appearance, and playable collision.

### From world state to the display

The app collects entity geometry, water and current flecks, the camera and its aim, distant-detail transitions, and the HUD. In the provisional 0.3.3 weather path it also samples the world calendar for lighting and prepares quantized cloud geometry. These are presentation inputs; choosing a sky color does not advance simulation time.

[Renderer::draw](../engine/src/render.cpp) uses SDL's GPU API. On the windowed path it acquires a command buffer and waits for/acquires the swapchain texture. It records dynamic copy work, then draws the sky, the weather layer in the inspected branch, visible terrain and world geometry, and translucent surfaces such as water. A separate HUD pass follows the resolved scene; the color target is blitted to the swapchain image and the commands are submitted. A fence used to protect a reusable *upload* buffer measures a different dependency from a frame's *present*. The offscreen path bounds frames in flight with fences of its own; its turnaround is not on-screen frame pacing.

### Where sound will fit

The 0.3.4 proposal places a footstep on a simulation event and playback on an independent device clock. A creek's location and a listener pose are changing state, not another one-shot on every draw. A held frame should not make the mixer repeat a footstep. Conversely, several device callbacks could succeed or miss their deadlines during one long graphical frame. The final paper must replace this proposed path with the implemented endpoint, queue semantics and measured callback behavior; do not add a callback duration to a CPU/GPU “frame total.”

```mermaid
flowchart LR
  T[Fixed world tick] --> V[Visible world state]
  V --> R[CPU draw preparation]
  R --> Q[GPU submission]
  Q --> D[Display path]
  T -. proposed event or state .-> C[Audio control]
  C -. bounded transfer .-> A[Device callback]
  A -.-> O[Output device]
```

## A measured example, not a release benchmark

Local input: `artifacts/world-traces/peaceful-pr-replay.csv`, SHA-256 `A3395F082B0746E2CFD3651188D54583C3593536F79699CF66EEB51BE56DBFF0`. The file contains **8,612** frame rows; **8,533** have `ready=1`. These rows span frames 79 through 8611. The figure uses the `frame_ms` column only, sorted numerically, with nearest-rank percentiles (`ceil(p × n)`, one-indexed). The filename and CSV do not establish hardware, exact executable, presentation settings or audio configuration. This historical checksum identifies the dataset, not the build.

```mermaid
xychart-beta
    title "Historical Peaceful replay: ready-frame intervals"
    x-axis ["p50", "p95", "p99", "max"]
    y-axis "Milliseconds" 0 --> 20
    bar [6.057, 6.141, 6.481, 18.061]
```

The median describes the common case. The maximum is a specific interval, not a diagnosis. Frames 3632, 3633 and 3634 report simulation ticks 2587, 2589 and 2589. Two ticks followed by none is legal: physics is trying to keep its own time, not to produce exactly one update per draw. Neither zero pending work nor a small commit timer proves that the GPU, operating system, pacing, or another subsystem caused the outlier. A profiler capture around that interval would be the next piece of evidence.

## Release evidence to collect

The release question is twofold: **what does a normal frame cost across the entire engine, and which audible or measurable problem did 0.3.5 actually improve over 0.3.4?** A believable mix is an outcome; equal average FPS cannot establish it. If the main improvement is audible rather than numerical, publish the level-matched listening example and say so.

1. **Freeze the comparison.** On the same Windows PC use the standard Windows Release executable and one checkout sequentially. At each revision record commit **and** dirty-diff identity, executable/shader/asset hashes, CPU, GPU, RAM, driver/OS, audio endpoint/rate/buffer, power mode, display refresh, resolution, VSync/frame cap, camera/seed, world clock, terrain settings and trace schema. Preserve each run's CSV, stdout and metadata. Do not move the canonical executable or silently substitute an offscreen run.
2. **Match the workload.** Capture settled Peaceful at rest; a fixed route from starter-house planks to the creek, pond, dive and return; and a streaming stress/backtrack. Include asset-warm and cold starts as separate populations, recording the exact reset/warm-up rule. Match simulation tick, camera, route, settings and weather. Mark water entry, resurfacing and backtrack. Use a repeatable scripted input fixture if available by release; a manual marked route is matched approximately, not an identical replay. Do not force the loon's normal behavior to fit a benchmark. A debug-triggered call belongs in a separate fixture.
3. **Use actual entry points.** In the inspected CLI, `--peaceful --sprint-replay` runs the authored garden/out-and-back replay, **not** the creek or pond route. For example, from the repo root:

   ```powershell
   .\build\windows-release\Release\world_playtest.exe --peaceful --sprint-replay --terrain-quality high --trace build/windows-release/paper-034-sprint-r01.csv
   ```

   Select a *new* filename for every run (the writer rejects existing files). F6 starts/stops an interactive trace; F7 marks a frame. Capture the on-screen route as well. `--tour` is not a drop-in substitute. Verify option names and the output schema against both release binaries before collecting comparison data.
4. **Isolate costs and failures.** Within each build compare the same route with audio active versus a true **no-mixer/no-device** control, if implemented. A muted output is not a disabled mixer. Separately compare settled versus streaming scenes with audio fixed. Repeat each condition at least five times, alternate conditions/order where feasible, and treat *runs*, not individual frames, as independent repeats. Match the captured time window or route segment rather than comparing different amounts of loading. Repeat one scenario with diagnostic tracing disabled or a lower-overhead sampler to estimate observer cost; `WorldTrace` serializes CSV in the frame loop and flushes markers.
5. **Measure what the current CSV misses.** Existing fields include `frame_ms`, `commit_ms`, `simulation_tick`, `pending_jobs`, `pending_bytes`, `gpu_bytes`, `collision_stalls`, and in the newer schema `detail_radius`, `workers`, `far_bytes` and `transition_bytes`. Treat engine-tracked terrain bytes as such, not process RSS or board-wide VRAM. Add distinct CPU spans for sim, adoption, distant work, scene preparation, acquire/submit wait and pacing; worker request-to-start/to-publish/to-collision-ready with request IDs; GPU timestamps where supported, and actual present timing if observable. Record per-callback duration and deadline, backend-reported underruns, dropped events and voice counts. Callback deadline = delivered frames / actual sample rate. A callback over budget is evidence of risk, not an observed dropout by itself. Record audio-control events outside the real-time callback; if event-to-output latency is claimed, use clock correlation or a loopback measurement and state its endpoint.
6. **Report distributions honestly.** By scenario/build list frame count, number of runs, run duration, p50/p95/p99/worst interval in ms, frames exceeding the chosen display budget, and collision-stall count **deltas**. Summarize each run before showing across-run range or paired differences. For audio report callbacks sampled, deadline misses, underruns and worst duration relative to the negotiated buffer. Present asynchronous worker, GPU and audio spans on separate lanes rather than stacking them into a fictional wall-time total.

**Figures pending the release captures:** a Mermaid x/y chart of per-build p50/p95/p99 frame intervals for a named matched route; a second chart of callback duration against the actual endpoint deadline under streaming stress; and a timing diagram of one identified long frame with queue/worker/audio overlap. Generate values from the archived runs, include the rows or compact table alongside each figure, record the Mermaid renderer version, and check the rendered result at blog width. If a counter is missing, say “not measured,” not zero.

**Publication gate:** both tagged or otherwise content-identified builds and matched traces exist; an example from each major subsystem has a source or measurement; the 0.3.5 changes are linked to observed 0.3.4 problems; charts regenerate from inputs; release code and prose agree; both authors review the draft. This document is a preparation artifact, not authorization to post it.
