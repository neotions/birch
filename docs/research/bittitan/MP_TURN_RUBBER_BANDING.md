# BitTitan multiplayer turns can stall, jump and reverse

**Confirmed in the native code at `81cd1f0` (BitTitan 0.10.3). Fix proposed, game unchanged.**

> **Status update (BitTitan 0.20.3, `main` @ `6fc902ca`):** Historical note. `resolvedSequence` acknowledgment (`games/bittitan/basin.cpp:835-846, 1023`), ground `pitchDelta` clamping (`basin.cpp:810-815`), and unsent look preview (`games/bittitan/game.cpp:758-761`) are now implemented in code. Live TCP frame-time pacing alternation (~29 ms / ~4 ms in the earlier trace below) remains unverified at runtime.

The host can acknowledge a turn while sending the angle from **before** that turn. The client then removes the turn from its prediction, displays the old angle and catches up on the next snapshot. Faster turns make the missing angle larger. Solo play bypasses this reconciliation.

I reproduced the apparent breakpoints with a constant 3° input per update in Downtown and Cinder Harbor. Only the arrival time varied. These are the first six camera steps of a ten-input sweep, rounded to degrees.

| Camera movement | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Current host | 3° | 0° | 6° | 0° | 6° | 0° |
| Processed inputs only, modeled | 3° | 3° | 3° | 3° | 3° | 3° |

Both reached 30° after the last snapshot. A test checking only the final angle misses the bug. The apparent threshold is **when input arrives within the 16.67 ms simulation cycle**. A turn can miss simulation but still make the snapshot roughly 8.33 ms later.

## How the camera loses a turn

1. [BasinClient::send](../../../games/bittitan/basin.cpp#L849) sends a numbered look delta, queues it and immediately applies it to the local player. [Input and player angles](../../../games/bittitan/basin.cpp#L50) use 32-bit floats. I found no horizontal angle grid in the pilot path.
2. [BasinHost::pump](../../../games/bittitan/basin.cpp#L490) runs at 120 Hz. The [scheduler](../../../engine/src/net_session.cpp#L364) tests the tick before incrementing it. With [divisor 2](../../../games/bittitan/basin.cpp#L323), even ticks simulate. The host flips an [initially false flag](../../../games/bittitan/basin.hpp#L76) and passes `!publish_, true`, so regular snapshots go out on **odd ticks**, when simulation skips.
3. [The server reads inputs before stepping and publishes afterward](../../../engine/src/net_loopback.cpp#L603). A turn arriving on an odd tick enters [BasinHost::input](../../../games/bittitan/basin.cpp#L478), which accumulates the delta and immediately sets `slot.sequence = seq`. [BasinHost::snapshot](../../../games/bittitan/basin.cpp#L626) writes that sequence beside a pose that still lacks the delta. [Game::advance_player](../../../games/bittitan/game.cpp#L2386) applies it on the next even tick.
4. [BasinClient::apply](../../../games/bittitan/basin.cpp#L964) drops every queued delta through the acknowledged sequence, loads the pose, then replays what remains. The snapshot has a newer game tick, so the stale-snapshot check accepts it. If rendered, the rollback lasts roughly one snapshot interval at 60 Hz. Draining several snapshots together can hide it.

## What the recording establishes

In the 30 fps clip, follow the cyan building corner beside the yellow C. It moves right between **7.967 and 8.000 s**, holds at 8.033 and 8.067, then jumps farther right at **8.100 s**. That shows stepping. The clip cannot reliably establish a one-update reversal or separate a capture hold from a game hold.

The supplied flight CSV also shows uneven pacing. All 993 adjacent intervals alternate between long and short across 994 samples, averaging **29.01 ms and 4.32 ms** respectively, including in menus. The average hides this at about 60 FPS. Across 570 gameplay samples, p95 was 29.71 ms, p99 29.96 ms and worst 30.29 ms.

Of 569 gameplay transitions, 50 repeated a tick and 46 advanced by multiple ticks. Tick 51641 held for five samples while the pilot was moving at 6.85 m/s. The next sample advanced five ticks and 0.57 m, consistent with normal travel shown in one jump.

[The recorder](../../../games/bittitan/pause.hpp#L221) samples [before network polling](../../../games/bittitan/play.cpp#L137). It measures loop intervals and omits input, aim, acknowledgments and display timestamps. The player's build and precise clip-to-log alignment are unknown. The trace cannot identify packet loss, GPU stalls or which specific frames hit the confirmed bug.

## Proposed fix

**An owner snapshot may retire an input only when its pose includes the result, or the host has explicitly discarded that input.** Keep the current 32-bit field, client prediction and 60 Hz simulation.

1. Keep `slot.sequence` for received input. Track a separate `resolvedSequence` per controlling session and control generation. Capture the highest sequence in the batch actually consumed by [Downtown](../../../games/bittitan/domination.inc#L650) or [Cinder Harbor](../../../games/bittitan/game.cpp#L2571). Commit it after processing that player's turn. In `snapshot()`, replace `own.word(slot.sequence)` with the owner's resolved sequence.
2. Never advance it on a skipped step or a lobby/intermission tick that retains input. Explicitly clear and retire ignored input so it cannot accumulate or replay on respawn. Keep the sequence monotonic within a grant. Reset pending state on ownership changes and keep bot, pilot and parked chassis state separate.
3. Publish regular snapshots immediately after simulation. Derive this from the scheduler's pre-increment tick and the same divisor. The probe modeled flipping `!publish_` to `publish_` and passed the three timing cases below. A standalone toggle can drift and [join and resume](../../../engine/src/net_loopback.cpp#L560) request snapshots independently. Enforce the sequence rule regardless of publication timing.

## Reproduction and acceptance

I used a temporary MSVC C++20 Release probe with the production send, host input, scheduler, snapshot, client apply and camera paths. It passed serialized inputs in memory and manually delivered newer snapshots. It bypassed TCP, SDL input and rendering. The proposed behavior was modeled by substituting the last processed sequence during serialization for one active pilot.

| Injected turn relative to simulation | Predicted yaw | First snapshot today | Next snapshot | First snapshot with proposal |
| --- | ---: | ---: | ---: | ---: |
| 0.20 rad before step | −11.46° | −11.46° | −11.46° | −11.46° |
| 0.20 rad between step and publish | −11.46° | 0° | −11.46° | −11.46° |
| 0.08 rad before, 0.12 rad between | −11.46° | −4.58° | −11.46° | −11.46° |

In each mode, 40 deliberately late 0.12 rad turns produced 40 reversals today and zero under the proposal. This measures a forced timing case. The frequency in live play is unknown. Delaying a snapshot across three inputs including a direction change moved yaw from −0.18 to +0.02 and back to −0.18 rad. The modeled fix held −0.18 throughout.

For a permanent regression test, send ten 3° deltas. Deliver odd-numbered inputs just after simulation and even-numbered inputs just before it. Delay each snapshot by one publication interval. Measure wrapped yaw from the camera direction after each update. Require 3° ± 0.01° every time, no reversal at ±π, and an empty prediction queue after the final acknowledgment. Repeat across reconnect, respawn and seat swaps with no old input carried over.

### What could remain

- **Pacing.** [Game::camera](../../../games/bittitan/game.cpp#L465) previews unsent movement only for aircraft. A pending 0.20 rad turn moved the pilot camera by zero in both modes. Compare solo and multiplayer on the same route. Log raw input, sent/received/resolved sequences, yaw before and after each snapshot, final camera yaw, snapshots drained, swapchain wait and frame limiter time. If yaw stays correct during holds, investigate pacing and preview unconsumed pilot look once at render time.
- **Pitch limits.** Starting at 1.40 rad, +0.20 then −0.20 in one host step predicted 1.28 but resolved to 1.40 even with corrected acknowledgments. The client clamps each input and the host clamps their sum. Preserve ordered pitch clamps in a separate fix.

### Verification status

| Windows x64 Release check | Result |
| --- | --- |
| Temporary native probe, `bittitan.exe --check`, `bittitan_motion` | Passed |
| `bittitan_airspace`, `bittitan.exe --domination-controls-check` | Lost connection |
| `bittitan_coop_acceptance` | Loopback failed, both children returned 10, zero bytes exchanged |
| `bittitan_host.exe --domination-check` | Bot tracking assertion failed |
| Full suite and live two-machine play | Not run |

Verify the implemented change over TCP before calling the player's issue fixed.
