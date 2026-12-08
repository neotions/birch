# Birch 0.5.6.1: documentation and audit readiness

**Documentation only.** Reviewed December 8, 2026. The playable binary
remains **Birch 0.5.6-alpha**. No CMake version, runtime, tests, assets, packs
or build workflow were changed by this milestone.

## What changed

- The [README](../README.md) starts with Birch Demo and the canonical Windows
  build, not the 0.0.1 Linux Fabric package.
- [Architecture](ARCHITECTURE.md), the [playtest guide](NATIVE_WORLD_PLAYTEST.md)
  and the [developer handbook](../wiki/Home.md) now explain the engine/game
  boundary, all seven picker choices, packed terrain, current flight controls
  and full-frame tracing. Early material remains available as history.
- The [documentation index](DOCS_INDEX.md) separates current instructions,
  test results, versioned records and proposals. The [independent review summary](#independent-review)
  gives a reviewer the baseline, evidence and unresolved questions.
- The [project summary](PROJECT_DIRECTION.md) is the short external-facing
  account of what Birch is, what it can do and where it still falls short.

## State at the initial handoff

| Surface | Observed state |
| --- | --- |
| Windows development binary | `world_playtest.exe --version` returned `Birch 0.5.6-alpha \| world playtest`; nine neighboring packs present. |
| Development source | Working checkout reports CMake 0.5.6 with many pre-existing staged, unstaged and untracked changes beyond Git HEAD. HEAD and local `origin/main` are `3df327979dbf7bb52aa9dc241f4a376e475d14b2`. |
| [Public source](https://github.com/neotions/birch/blob/main/CMakeLists.txt) | Public main's observable CMake version was 0.4.5.3. It is not the local 0.5.6 preview. |
| [Public Releases](https://github.com/neotions/birch/releases) and [Wiki](https://github.com/neotions/birch/wiki) | No releases were visible at the time checked. The native Wiki route redirected to the repository. The updated `wiki/` source is local; nothing was pushed, tagged or published. |
| Independent audit | Completed on the local candidate after the initial handoff. See the results and limitations below. |

Existing test and benchmark records are cited in the handoff. This milestone
used documentation/link checks and an executable version check, not a new
playtest, compatibility certification, or clean-room reproducible build.

## Documentation checks

The audit inventoried 76 existing Markdown pages across repository entry
points, the wiki, docs and game documentation. The final sweep checked inline
relative paths and Markdown heading fragments across the updated inventory.
The review also checked source and binary fingerprints against the local baseline. External verification was scoped to publication prerequisites
and the public Birch entry points, not every historical citation.

## Independent review

**Verdict: targeted refactors, not a rewrite.** On the reviewed Windows
0.5.6-alpha baseline, the independent reviewer matched 17 source witnesses and
the executable, found all nine world packs, and reported 241 passing prebuilt
CPU CTest cases. This was not a clean rebuild, GPU pass, native Linux/macOS
verification, or release certification. Raw review notes and traces stay local.

- **Distribution:** The next packaging cleanup should verify the installed
  lighting shader and exclude local notes from both archive contents and
  provenance. Verify the actual extracted package before calling it ready.
- **Flight performance:** Investigate the minimap and distant terrain seams
  separately. Both had evidence of main-thread packed-column decoding. Upload
  fence waits are a third path; confirm GPU-byte accounting before tuning budgets.
- **Structure:** Preserve the engine's existing flight, terrain and entity
  interfaces. Incrementally move the remaining demo-specific rules out of the
  engine and split the overloaded native session host.
- **Validation:** Treat formatting debt, GPU test labeling, and incomplete
  clean/native build coverage as separate follow-ups, not as passed gates.
