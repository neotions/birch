# Birch engineering standards

This is the shared standard for people and agents working on Birch. Apply it to
the change in scope; it does not imply that existing code already meets every
rule or authorize a cleanup of unrelated code. [Project direction](PROJECT_DIRECTION.md) explains why Birch
exists; [architecture](ARCHITECTURE.md) describes what the current build does.

## 1. What we're building

Birch is a native engine for living voxel worlds. A loon diving beneath the
pond, a flashlight losing its charge, and a plane taking off over a valley
should exercise real systems. The demo is where we prove those systems work.
It is not the reason to hard-code one world's rules into the engine.

- **The engine owns capabilities and invariants. The game owns meaning.**
  The engine validates an item use, changes attributes, and executes timed
  effects. The game defines what a berry cures and when a chest opens.
  The engine can provide a reusable flight movement mode; a game supplies
  the airplane, coefficients, visuals, and control feel. If a proposal
  needs a named world, quest, or creature in generic code, stop and name
  the missing capability before adding the exception.
- **Everything in the game world is an entity.** A blade of grass does not
  need its own draw call or a tick every frame. Plants, animals, items, and
  players still belong to the same identity model; an inspectable flower
  cannot be only pixels in a terrain mesh. Batch rendering and simulation,
  and materialize streamed instances where appropriate, without letting the
  renderer be the only place an object exists. Terrain cells are spatial
  data, not a mandate to allocate an entity object per voxel.
- **Author in data; execute in native code.** Prefer typed definitions and
  coefficient tables for repeated rules. Lua can describe values, effects,
  and transitions; C++ validates and executes the hot path. Don't add a
  callback per entity or voxel per tick. Preserve existing Fabric scripting
  contracts. Don't replace readable code with a homegrown scripting language.
- **Shared engine, distinct worlds.** A world may choose its content and hide
  a map or turn off a movement mode. That does not remove the capability
  from the engine or justify a fork of the runtime. When a shared change is
  supposed to be optional, test one world with it on and one unchanged.

- **Shared game rules belong to the game, not a zone.** Dangerous Cavern
  owns XP awards and the decision to show hit feedback. The overworld and
  dungeon use the same confirmed-hit policy; each supplies its own eligible
  actors and encounter rewards. Birch supplies reusable events, state, and UI
  components, not Cavern policy. Test the overworld, the dungeon, and a return
  to the overworld before calling a shared combat change verified.

## 2. The contracts code must protect

| Area | Rule | What to test or review |
| --- | --- | --- |
| State ownership | One authoritative writer for each state. Input, UI, audio, and animation submit intent or consume results; they don't mint gameplay facts. | An item used through the bag and an item used through the action bar take the same validated path; a rejected use emits no success event. |
| Simulation time | Commit gameplay at fixed-tick boundaries. An event says what happened; a handler submits a new command rather than recursively mutating current state. Make ordering and repeat policy explicit. | A threshold crossing or a completed interaction fires once, independent of frame rate; replay and UI refresh do not apply it again. |
| Identity and lifetimes | Use stable IDs and validate generations or revisions across deferred work. Make owning versus borrowed data visible in C++ types. | A result for an evicted column, despawned entity, or expired mount grant cannot apply to its replacement. |
| Terrain truth | Exact occupancy, map/navigation, and exterior views are distinct contracts. The world owns query truth; graphics consume it. Unknown, pending, corrupt, and known air are not interchangeable. | A map can show a basin where the exterior sees the roof, but neither view authorizes collision or edits. |
| Parallel work | Workers take bounded requests and immutable inputs. The owner validates results before publishing. Keep collision and GPU readiness explicit rather than assuming one from the other. | Move or edit while work is pending. Prove stale tickets are discarded and resource limits hold without silently widening a queue. |
| Storage | Separate pack format, recipe revision, and live edits. Validate lengths, versions, counts, and other file inputs before allocating or applying them. An immutable base pack is not a save system. | Test truncated or invalid data, intentional erasure versus unavailable data, and failed-write recovery before claiming durability. |
| UI and sound | Prefer clean, readable components that games can style. Default to neutral translucent panels, readable labels and values, and clear feedback tied to actual outcomes. | Test the real input, legibility in busy or dark scenes, and whether feedback makes cause and effect obvious. Don't add unsolicited tutorial tooltips to demos. |

## 3. How we write code

1. **Keep the existing entry point real.** Before editing, trace the requested
   behavior from input or data to the authoritative state and visible result.
   For a change to the public API, name the owner, callers, lifetime, error
   behavior, compatibility impact, and minimum test. Don't build a second path
   just for the demo or a test.
2. **Prefer straightforward C++20.** Follow the nearby code and repository
   formatter. Use RAII for resources, explicit ownership, named units and
   limits, and typed request/result states. Check narrowing and overflow at
   boundaries. Don't add a dependency, public abstraction, or subsystem for a
   one-off unless the added cost is justified.
3. **Comment the reasoning, not the syntax.** Explain an invariant, ownership
   boundary, synchronization rule, fallback, tradeoff, or non-obvious unit
   where the reader needs it. Keep comments with the code they describe.
   Prefer named functions and data over a growing nest of feature branches.
4. **Keep diffs reviewable.** Don't mix behavior changes with whole-file
   formatting or unrelated renames. Use the pinned formatter on touched code
   where practical; log pre-existing failures separately. Do not weaken a
   warning or test to get green without documenting the reason and scope.
5. **Design for scale, then prove it.** CPU parallelism first; GPU compute
   when the workload and measurements justify it. Keep I/O, decode, mesh
   work, and waits out of latency-sensitive loops where practical. Expose
   budgets or quality knobs with useful ranges instead of assuming low-end
   hardware. Measure memory, p95/p99 and worst frames, and queues under the
   same route, build, and settings. Don't call CPU submission timing GPU time.
6. **Protect the working copy and release.** Use the existing Windows Birch
   checkout and the canonical build/windows-release/Release folder. No
   worktrees or surprise build folders. Don't overwrite user changes or
   interrupt play without approval. No private traces, audit mailboxes,
   local agent state, or unlicensed assets in a commit or an archive. A push
   to main can publish; audit the change and artifacts before doing it.

### GCC numeric conversions

Linux builds use [`-Wconversion -Werror`](../cmake/Platform.cmake). Before
pushing, review changed arithmetic in headers and source files for integer
ticks, counts and indices mixed with floating-point values. Check the range
and precision first. Convert the operand where the calculation changes units
or precision. A cast on the result leaves implicit conversions inside it.

For example, `Burst::lifetime(type)` returns an integer tick count. With a
`float` scale, `int(lifetime(type) * std::sqrt(scale))` failed the Linux
build. Use `int(float(lifetime(type)) * std::sqrt(scale))` for these small
bounded values. The outer conversion intentionally truncates fractional ticks.

Run `py -3 scripts/check_bt_host.py` to check local edits. Before pushing,
run `py -3 scripts/check_bt_host.py HEAD` or replace `HEAD` with the exact
outgoing commit to exclude unrelated edits. This uses GCC on PATH or
`.tools/w64devkit/bin/g++.exe` to check `host_main.cpp` and its included
headers with `-fsyntax-only -Werror=conversion`. The dedicated build relaxes
conversion errors for four shared sources. The same code in a header can
still fail the host build.

For a full Linux compile, use the same dedicated target as
[CI](../.github/workflows/bittitan-main.yml).

```bash
CC=gcc-13 CXX=g++-13 cmake -S . -B build/linux-dedicated -G Ninja \
  -DBIRCH_DEDICATED_SERVER=ON -DBIRCH_SCOPE=bt -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux-dedicated --target bittitan_host --parallel 4
```

If Linux is unavailable locally, check the pull request's Linux job before
merging. A passing Windows build alone leaves this check open.

## 4. Evidence required to call it done

For player releases, follow the [itch.io patch notes checklist](PATCH_NOTES.md). Record the completed channel build and verified post URL separately. Flag any pending step.

- **Behavior:** Show the acceptance case and a negative or unchanged case.
  Use a regression test that would fail on the old behavior when feasible.
  A button appearing is not proof the action works. Test the actual route or
  control, and confirm the result comes from the intended system.
- **Performance:** Record the baseline, exact build and command, fixture,
  machine, settings, and measurement limitations. Include enough runs to
  separate a change from noise. A scripted trace proves its sampled route;
  it doesn't certify interactive play.
- **Play and packaging:** Distinguish compile, tests, offscreen render, live
  Windows play, and running a package after extraction. A version check is
  not an asset load. For release tooling, verify archive contents and
  provenance, then boot a packed world from an extracted archive with an
  unrelated working directory. Say what was not verified.
- **Record:** Update the active doc or release note when a contract, workflow,
  control, or known limit changes. The write-up should separate shipped,
  measured, proposed, and untested. Don't silently promote old evidence.

## 5. How the three agents apply this

Keep one common standard here, a short entry point in AGENTS.md, and
role-specific obligations in the [agent configurations](../.codex/agents/README.md).
No agent should carry its own copy of the engine philosophy.

| Role | Owns | Returns |
| --- | --- | --- |
| Developer | Trace and implement the approved change on the actual code path. Flag a real architecture decision before silently changing the boundary. | Changed paths, ownership decisions, exact tests/results, what played or did not, and any remaining risk. |
| Researcher | Investigate a decision before implementation. For substantial asks, run at least three distinct passes: establish the baseline and options; challenge the leader with evidence or a counterexample; revise and state what would overturn it. | Recommendation, alternatives, primary sources, reproducible measurements, and acceptance gates. Label synthetic evidence. |
| Reviewer | Independently inspect the diff and real callers. Challenge stale state, failure paths, disabled worlds, and missing evidence. Stay read-only unless explicitly assigned a separate implementation task. | Findings by severity and location, triggering case, impact, smallest verification, and limits. Silence isn't approval. |

**Review rule:** Block on violated invariants, loss of user work, or a missing
test for a consequential claim. Offer readability and style suggestions as
non-blocking unless they hide correctness or ownership. Apply the standard to
the change under review, not as an excuse to rewrite Birch.

## 6. Proposed development workflow (not enforced yet)

**Status: Draft. Not enforced yet.** This describes a proposed handoff, not a new requirement. It does not change the existing engineering standards, agent configurations, or approval rules.

- **John** requests the edit, decides scope and what counts as done, and decides what ships.
- **Administrative layer (Dot)** drafts the handoff, records the exact build and evidence, and reports blockers or unverified behavior. It does not implement changes or approve its own work.
- **Audit layer** records acceptance criteria before implementation and checks the evidence afterward. It routes research only where needed and sends concrete gaps back for rework. A green test does not verify behavior it never exercised.
- **Existing agent configurations:** Birch Researcher investigates and cites sources; Birch Developer implements the scoped edit and runs focused checks; Birch Reviewer independently checks evidence and stays read-only.

```mermaid
sequenceDiagram
    actor J as John
    participant A as Dot / Admin
    participant Q as Audit layer
    participant R as Birch Researcher
    participant D as Birch Developer
    participant V as Birch Reviewer

    J->>A: Request an edit
    A->>Q: Submit scope and acceptance criteria
    opt Research needed
        Q->>R: Ask a focused question
        R-->>Q: Return findings, risks, and sources
    end
    Q->>D: Assign the scoped edit and checks
    D->>V: Submit diff and focused test evidence
    V-->>Q: Return independent verdict and gaps
    loop While criteria are unmet
        Q->>D: Return specific rework
        D->>V: Submit the revised diff and evidence
        V-->>Q: Recheck and return verdict
    end
    Q-->>A: Return verification status and limits
    A-->>J: Report evidence and what was not verified
    Note over J: John decides what ships
```
