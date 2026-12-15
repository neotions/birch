# Dangerous Cavern input timing

**Investigation and Windows candidate check · 14 December 2026 · [0.7.0 plan](RELEASE_0_7_0_PLAN.md)**

A player reported sluggish input in co-op and possibly solo. The affected version, device, settings and type of input are unknown. I reproduced one way co-op can defer movement. The solo test showed a gradual start and stop. The candidate changes co-op keyboard ordering. The player's specific delay remains unconfirmed.

## What the tests found

| Check | Observation | Interpretation |
| --- | --- | --- |
| Packed Birch Brook, direct solo movement | Feet and eye moved 2.6 mm on the first 120 Hz step. Walking reached 5.6 m/s at step 18 (150 ms). After release, X displacement first reached zero on step 15 (125 ms), about 31 cm farther along the path. | The [shared motor](../engine/src/physics.cpp) accelerates and brakes gradually. Those intervals describe motion after input has reached the simulation. The test bypasses the keyboard, event loop and screen. |
| Local co-op, controlled input timing | At 30, 60 and 120 simulated frames/s, a press or release could first reach the movement stream in the **next** frame. At 60 fps that is one 16.7 ms frame interval. A different point in the tick cycle allowed same-frame delivery. | The order of client polling and input sampling matters. This is specific to the co-op movement stream. It does not explain solo or establish a constant delay. |
| Two older local F6 recordings from December 11 | The recorded aim vector changed in the same row for all 1,026 nonzero mouse-delta frames with a consecutive active predecessor. Swapchain wait p99 was under 0.14 ms in each. | These were co-op traces with a 120 fps cap at 2560 × 1440 and 8× MSAA. Neither is tied to the player's report. F6 cannot see time before event handling or when a pixel reaches the screen. |

**Shared path.** [The host](../app/world_host.cpp) drains SDL events once per frame, updates mouse look directly and samples held movement keys. A very short press and release between samples can end with a released key. [The windowed renderer](../engine/src/render.cpp) requests VSync and can wait for a swapchain image after input. The optional software frame cap sleeps before the next poll. Removing that cap leaves VSync requested. These are places to measure on the affected setup.

**Co-op path in 0.4.8.1.** The host calls `replica->poll` before processing SDL events. [Client::poll](../games/dangerous_cavern/campaign_client.cpp) produces elapsed input ticks using the previously held keys. [Campaign presentation](../games/dangerous_cavern/campaign_presentation.cpp) then sets the new motion and pumps again before prediction. If no tick crosses during that gap, the predictor receives only the older motion. The client can therefore appear to start or stop late even on localhost.

## Candidate comparison

The updated [client](../games/dangerous_cavern/campaign_client.cpp) collects network traffic first. The [host](../app/world_host.cpp) sends remapped key edges with their original SDL event age, limited to 100 ms. The client produces elapsed ticks up to each event before changing the held state. A complete press and release between ticks can still supply one tick of input. The end-of-frame sample carries the directional keys and analog axes separately, including after returning from the Bag. This preserves a remaining stick deflection on key release.

In the [standalone probe](research/cavern_input_probe.cpp) the timestamped edge was already eight milliseconds old when the simulated render poll ran. Each row covers 12 transitions across 30, 60 and 120 simulated frames per second. The phase is the fraction of the fixed step accumulated at poll time.

| Phase | Legacy transitions reflected by frame end | Timestamped transitions reflected by frame end |
| --- | --- | --- |
| 50% | 0 of 12 | 12 of 12 |
| 94% | 12 of 12 | 12 of 12 |

The legacy path applies the newly polled state one millisecond after the network poll. The early control applies it before the whole elapsed interval and can change past ticks. At 30 fps and phase 50%, the timestamped case records three previous ticks followed by one changed tick. A key arriving after the most recent tick still waits until the next step. This controlled comparison establishes ordering, without estimating how often a player encounters the condition.

The candidate's solo probe output matched the saved 0.4.8.1 trace byte for byte. The comparison used 24 settling ticks, 24 moving ticks and 22 released ticks. Acceleration, braking, input sensitivity and presentation pacing remain unchanged.

## Reproduction

Windows x64, Ryzen 9 5900X, VS 2022 Build Tools 14.44. The original captures used source at 7617690 and the existing 0.4.8.1 Release packs. For 0.4.9 use the probe target in this checkout. The loopback probe creates a private local test host.

```powershell
$release = 'build/windows-release/Release'
& .tools/python/cmake/data/bin/cmake.exe --build --preset windows-release --parallel 1 --target cavern_input_probe cavern_campaign_network_tests
& "$release/cavern_input_probe.exe"
& "$release/cavern_input_probe.exe" loopback
& "$release/cavern_campaign_network_tests.exe" '--gtest_filter=ClockedCampaign.*:CavernCampaignTransport.*'
```

The seven focused tests passed. They cover elapsed ticks, short taps, resuming while holding a key, mixed keyboard and stick input, a delayed control grant, snapshot timeout, proof expiry and a complete grant arriving immediately before a close. Logs for this checkout are in `artifacts/birch070/` under `solo-post.log`, `co-op-post.log` and `clocked.log`.

## Next measurement before tuning

Use normal **Play** and **Host Local** on the same build, class, location, refresh rate and settings. Record the executable hash, frame cap and controller type. Use F6 and mark repeated turns, short taps, direction reversals and action presses with F7. Repeat at 60 fps and uncapped with graphics at Current. Compare movement onset separately from the time to full speed. Check frame and swapchain waits, pacing, stalls and prediction corrections. Co-op polling starts before the current frame-work timer.

If the delay persists, correlate SDL event age, first generated input sequence, predicted eye or local pose, and submission time. For actual end-to-end delay, record the physical input and display together with a high-speed camera. Keep any motor experiment independent of scheduling changes.
