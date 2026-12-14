# Dangerous Cavern 0.4.2.1 and Birch 0.6.4.1

Windows playtest patch, December 12, 2026. Based on [Into the Dark](RELEASE_0_6_4.md).
The [0.4.3 list](DANGEROUS_CAVERN_0_4_3.md) holds the next combat and aiming changes.

## Fishery crash

Two reports placed the exit near Ned, first when interacting before the
Old Knock fight and later on entry alone. The original Windows event logs
had no matching fault. Starting a client already inside the Fishery passed.
Walking from the Flutes into the building reproduced the error
`World exceeds resident GPU byte budget` with Ned in focus, without pressing F.
It is a reproducible explanation for the symptom. The original sessions
had no recorded stack to compare.

Birch now lets a world defer outer terrain detail under memory pressure.
Nearer detail wins. Deferred requests stay out of the queue until observer
demand changes. The ordinary retirement and stale-ticket paths reclaim
buffers and colliders. Required collision, spawn neighborhoods and active
edit columns are protected. An impossible required allocation can still fail.

Knockwater opts in for solo and multiplayer clients. It requires up to
three visual rings on arrival and reserves 48 MiB of the terrain budget
against optional prefetch. The Standard limit stays at 512 MiB. In a
Windows Vulkan traversal from the extracted client, peak terrain buffers
reached 485,958,240 bytes (463.4 MiB). This measures terrain buffers only.
The client walked through both doors and exited normally. Separate first-talk
tests from either side of Ned and a shelf pickup passed. Ned now gives
instructions before Old Knock and the first conversation grants no buff.

## Lighting

Outdoor moving water, falling sheets and currents now use atmospheric
light at night. Local light is added separately. Alpha and the interior
lighting calculation are unchanged. Matched 23:00 Brook captures reproduced
the bright cyan river and showed the darkened result. GLSL and Metal were
updated together. The three Vulkan shader modules were regenerated with
SPIR-V validation and matched the shipped hashes.

## Player reports

The explicit Windows build option `BIRCH_PLAYTEST_DIAGNOSTICS` enables
supervision independently of the version suffix. A failed desktop launch
opens a terminal with **C** to copy the report and **Q** or **Esc** to close.
The next launch offers review. The supervisor retains a pending and a
last reviewed report in the product's local diagnostics directory.
The report includes product, build, pack versions, UTC time, process status,
available exception offset, game mode, area, focus category and up to ten
events. Only developer-defined tags are used. Recent game actions can be
distinguished from server acknowledgments. The Windows Release symbols
stay outside the player ZIP.

A [separate optional Go collector](../services/dcreports/README.md) supports
explicit HTTPS submission after preview. The public playtest ZIP has no
reporting endpoint. The account service is independent. Automatic reconnect
remains in place and a failed connection returns a reason and rejoin hint.

## Release checks

- 25 focused Release CTests passed, including the new walk, interaction,
  streaming, edit, rendering, lighting, diagnostics, co-op and Fabric checks.
  Both Go suites passed, including temporary loopback TLS report submission.
- A dedicated fixture exercised native faults, handled errors and clean exits.
  An isolated client with a deliberately invalid development path verified the
  redirected launch, actual terminal prompt, Q exit and saved report.
  The manual copy action and the itch application itself were not exercised.
- Reproduce using `dangerous_cavern.exe --diagnostic-run --frames 15 --cavern-preview fishery-walk --audio-off`.
  The supervised command-line path omits the interactive failure prompt.
  Other checks use `ned-north`, `ned-south`, `fishery-shelf` and `brook-night`.
- The client ZIP has 55 files and SHA-256
  `1b1d76fa5bb60416ec95ac8d84d17683ac594b26c1d60aa3e778e0f26378c856`.
  Its extracted client passed all five checks from a separate working directory.
  The public ZIP includes the sign-in helper. The campaign executable,
  reporting server, debug symbols and private server files stay out.
- The old service was offline before cutover. Its log reported an unexpected
  campaign exit without a cause. A verified backup preceded deployment of
  the 0.4.2.1 account service and native host. No character reset was performed.
- Native Metal, a live Discord internet playthrough, end-to-end remote report
  delivery from the Windows client and the full repository suite remain untested.
  No itch upload was performed.

See the [open playtest workflow](../games/dangerous_cavern/HOSTING.md#open-playtest-releases)
for packaging and server restarts.
