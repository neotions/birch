# Dangerous Cavern 0.4.5.1 and Birch 0.6.5.1

This patch keeps [the Swallow](DANGEROUS_CAVERN_0_4_5.md), Brook 12 and Knockwater 6. It changes how Birch admits terrain into memory and how Dangerous Cavern handles levels and Ranger combat. Update the Windows client, Discord helper and simulation host together.

## What players will notice

- **Ranger** gains 5 Focus per second, including when idle. Bullseye costs 30 Focus, which takes six seconds to replace through passive recovery. Its nine-second cooldown, seven-second shot window, guaranteed 1.5× critical hit, +8 Focus for avoiding an attack and −12 for taking a damaging hit are unchanged.
- **Bullseye** flies straight at 57 m/s from the Bow and 70.68 m/s from the Longbow. Both are 50% faster than the previous special. The aim indicator and actual shot share speed and acceleration. Ordinary arrows still arc.
- **Leveling** costs twice as much XP at every step. Damage awards, saved fractional XP, equipment, coins and character choices are unchanged. A saved character can be a lower level with the same XP. For example, 1,371.75 XP now gives level 5. The main 1,499 XP route reaches the Tarn at level 5 from a fresh start. Adding Old Knock gives 1,919 XP and level 6.

| Level | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Total XP | 0 | 166 | 402 | 742 | 1,222 | 1,882 | 2,742 | 3,802 | 5,062 | 6,522 |

## Why the cave approach could close the game

Walking brings new detail into view while keeping two rings behind the player for backtracking. A single camera placed at the cave mouth never builds the same working set. The old Standard preset capped terrain buffers at 512 MiB. It charged the 40-byte CPU draw vertex for every 20-byte native GPU vertex. The cost of a staged buffer counted immediately, even before the terrain was visible. Only worlds with a configured prefetch reserve could shed optional columns. The Brook hit a fatal budget check before the next allocation was attempted.

## What Birch now guarantees

- The native adapter reports the same packed payload size used by the renderer. A successful allocation is charged once, including interrupted uploads and detached edits. Publish transfers the charge. Cancellation and retirement release it. CPU worker limits and per-frame upload limits still measure their original data.
- Windows queries [the process's local video memory budget and usage](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nf-dxgi1_4-idxgiadapter3-queryvideomemoryinfo) when mounting a normal streamed view. Birch allows one third of unused budget for that view, with a floor for the primary collision ring and edit reserve. It allocates only requested terrain. Ambiguous adapters and unavailable measurements use the preset. Small fixed worlds and explicit detail-radius experiments retain their configured limits.
- Under pressure Birch drops the farthest eligible detail, including interrupted uploads, or defers a lower-priority request. Collision around every observer remains mandatory. Only visual warmup may shrink. An observer change restores the desired radius and makes deferred columns eligible again. Optional work stays dormant while stationary.
- A rejected buffer allocation also triggers reclamation. An edit that cannot fit can fail without replacing its old terrain. If removing all optional detail cannot make nearby terrain safe, interactive Cavern warns the player and returns to the title screen. Unsaved progress can be lost in that last resort. Automated runs still report failure.
- F6 traces include `pressure_evictions`, `pressure_deferrals` and `warmup_visual_radius`. The end-of-run summary includes the process budget, usage at mount and actual terrain ceiling. These figures distinguish terrain payload from whole-process GPU memory.

## Reproducing the walk

Run in the checkout after the canonical Windows Release build. The first test keeps the original 40-byte metered adapter under the 512 MiB ceiling to force pressure even on a large GPU. The second runs a real Vulkan view and character motor.

```powershell
$release = 'build/windows-release/Release'
& "$release/dangerous_cavern_tests.exe" '--gtest_filter=*TrailGpu*'
& "$release/column_runtime_tests.exe"
& "$release/dangerous_cavern.exe" --frames 1 --terrain-quality standard --audio-off --cavern-preview trail-walk
```

| Check | Observed on Windows x64 |
|---|---|
| Original packed walk | Failed at column (26, 21) with 116 live buffers and 533,641,440 charged bytes before the next request. |
| Patched metered walk and backtrack | 252 publications, 12 pressure evictions, peak 536,104,320 bytes under 536,870,912. No charge remained after teardown. |
| Extracted ZIP, Radeon RX 5700 XT, Vulkan, Standard | Crossed (26, 21) and reached the mouth. Terrain peaked at 274,932,840 bytes. No collision stalls, pressure evictions or deferrals. Four visual rings throughout the ready frames. |
| Memory sample at mount | Windows process budget 7,741,161,472 bytes, usage 105,512,960 bytes, terrain ceiling 2,545,216,170 bytes. |
| Pressure fixtures | Two observers, interrupted upload, device refusal, impossible minimum, backtracking, stationary drain and restored visual warmup passed. |

The final local checks covered 82 game tests, 33 campaign tests, 17 engine and integration checks including Vulkan, streaming, edits, diagnostics and Fabric, and 7 further Cavern CTest checks. Both Go suites passed, including a native account restart with a temporary fractional XP profile. The Windows client archive passed 69 entry checks. Its title screen and walk ran from an unrelated working directory.

The pressure fixture injects a rejected buffer. Physical device exhaustion and the interactive last-resort warning were not exercised on hardware. Multiplayer checks used loopback. External Discord sign-in, a friend's internet connection, Metal and a human balance run remain unverified.
