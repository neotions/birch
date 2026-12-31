---
name: birch-build
description: Compile or rebuild the Birch engine, Bit Titans, or Dangerous Cavern locally with the correct desktop scope. Use for build-only requests and diagnosing compile or link failures.
---

# Build Birch locally

Follow root AGENTS.md and `docs/BUILD_SCOPES.md`. Run from the existing checkout root. For a build plus tests, use `scripts/check.py` directly since it already builds the selected targets.

## Select one command

For a player release candidate, prepare versioned notes using `docs/PATCH_NOTES.md` before building. Report the draft path. A local build does not publish a devlog.

| Requested output | Windows command |
| --- | --- |
| Engine libraries only | `py -3 scripts/build.py --scope engine` |
| Bit Titans | `py -3 scripts/build.py --scope bt` |
| Dangerous Cavern | `py -3 scripts/build.py --scope dc` |
| Both active games and engine | `py -3 scripts/build.py --scope active` |

Use the named target. When building the current changes, choose the affected game or `active` for shared engine changes. The default scope is engine only. Reserve `legacy` for explicit requests. For a Linux dedicated host follow the matching section of `docs/DEVELOPMENT.md`. The BT desktop client requires Windows.

## Build and report

1. Use the canonical `build/windows-release/Release/` output on Windows. Wait for other builds and checks in that tree to finish. If a running game or host locks a file, preserve the session until closing it is authorized.
2. Run the selected command. `scripts/build.py` configures the scope, builds `birch_build` with testing off and verifies the cache. A bare preset configure resets scope. Old executables in Release cannot establish which targets built.
3. On failure, identify the first actionable configure, compiler or linker diagnostic and affected target. Consult `docs/DEVELOPMENT.md` for missing prerequisites. For a selection mismatch, resolve concurrent use before rerunning the same command.
4. Report command, platform, scope, outcome and relevant output paths. Check whether Go was detected if account binaries matter. State that build-only skipped tests and play. Keep packaging, publishing and host changes separate.
