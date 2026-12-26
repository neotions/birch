# Birch SWE Bible

**Could a teammate change one rule tomorrow and predict everything that would
change with it?** If tuning the depth at which a player starts swimming also
changes when they stop, the code has hidden a decision. If fixing it requires
editing the HUD, the server and a demo, the design has scattered that decision.

Use this guide when writing or reviewing a change. The
[engineering standards](ENGINEERING_STANDARDS.md) remain the shared rules.
[Project direction](PROJECT_DIRECTION.md) explains the engine's purpose and
[architecture](ARCHITECTURE.md) maps the owners. For a reusable agent prompt,
see [Find and remove AI slop](FIND_AND_REMOVE_AI_SLOP.md).

[Follow a feature](#follow-a-feature) · [Make code readable](#make-code-readable)
· [Choose an abstraction](#choose-an-abstraction) · [Challenge a cleanup](#challenge-a-cleanup)
· [Review a patch](#review-a-patch) · [Check the evidence](#check-the-evidence)
· [Research](#what-the-research-changes)

## Follow a feature

Start with a sentence a player could prove wrong.

> If I take everything from a chest with an almost full bag, I keep what fits.
> When I reopen the chest, the remaining items are still there. A click sent
> from the old window cannot claim anything from the new offer.

That promise identifies the state that must survive and the failure case.
Follow it through Dangerous Cavern to find who owns the decision.

| Question | Where to look | What a reviewer should check |
| --- | --- | --- |
| What did the player request? | [LootWindow](../games/dangerous_cavern/loot_window.hpp) | The request carries a row and the offer serial. A click alone cannot grant inventory. |
| What crosses the network? | [Campaign client](../games/dangerous_cavern/campaign_presentation.cpp) and [protocol](../games/dangerous_cavern/campaign_protocol.hpp) | The client sends the row as `slot` with `offerSerial`. The decoder checks the row range and requires a nonzero serial. A well-formed request can still be stale. |
| Do both entry points agree? | [Solo tick](../games/dangerous_cavern/session_runtime.hpp) and [campaign host](../games/dangerous_cavern/campaign_host.cpp) | Both reach `trail::take_loot`. A new input binding should reach the same operation. |
| Does the request still belong here? | [Provisions](../games/dangerous_cavern/provisions.hpp) and [reward rules](../games/dangerous_cavern/trail_rewards.hpp) | `looting` checks actor, serial and remaining stock. The transfer checks current eligibility and reach. Each successful row commits independently. |
| What proves it? | [Reward tests](../tests/cavern_dungeon_reward_tests.cpp) and [network tests](../tests/cavern_campaign_network_tests.cpp) | `TrailRewards` tests partial grants directly. Search for `PersonalLootPersistsAcrossReconnect` to see a pre-disconnect request sent after reconnecting. Neither test presses the button in the client. |

**Design consequence.** Birch's [LootPanel](../engine/include/birch/loot_panel.hpp)
can select a row in any game. Cavern decides who earned the item and what
stays in the chest. A change to chest eligibility belongs in Cavern. A fix
to how keyboard selection skips a disabled row belongs with the panel. The
same seam works for BitTitan. A weapon decides when it fires, and a renderer
can light the scene from that result. Lowering the light budget must leave
damage unchanged.

Before adding a feature, write down the request, who may commit it, how the
result becomes visible and one outcome that must remain impossible. For an
engine option, name a second world that should stay unchanged. This is often
enough to find a misplaced rule before writing code.

## Make code readable

### Name the decision that is easy to change incorrectly

In [world_play.cpp](../engine/src/world_play.cpp), two entry points use
`classify_water_movement`. The player and each game actor carry their own
previous movement state. Here is the expression at revision `9099cce`.

```cpp
return depth >= (previous == WaterMovement::swimming ? .68F : .92F) ? WaterMovement::swimming
     : depth >= (previous != WaterMovement::dry ? .06F : .13F) ? WaterMovement::wading
     : WaterMovement::dry;
```

Suppose the request is to make it easier to **start** swimming. Which literal
should change? This illustrative rewrite gives the swim and wade decisions
separate names. It preserves the thresholds and comparison order.

```cpp
WaterMovement classify_water_movement(float depth, WaterMovement previous) {
    const float swimThreshold = previous == WaterMovement::swimming ? .68F : .92F;
    if (depth >= swimThreshold)
        return WaterMovement::swimming;

    const float wadeThreshold = previous != WaterMovement::dry ? .06F : .13F;
    if (depth >= wadeThreshold)
        return WaterMovement::wading;

    return WaterMovement::dry;
}
```

The entry value is `.92F`. The lower `.68F` threshold lets a swimmer remain
in that state as depth fluctuates. The difference between entering and leaving
a state is called **hysteresis**. The useful comment explains why replay
must restore [the previous water state](../engine/include/birch/world_play.hpp)
alongside the motor.

| Sampled depth in metres | Previously dry | Previously wading | Previously swimming |
| ---: | --- | --- | --- |
| 0.05 | dry | dry | dry |
| 0.08 | dry | wading | **wading** |
| 0.13 | wading | wading | wading |
| 0.68 | wading | wading | **swimming** |
| 0.80 | wading | wading | **swimming** |
| 0.92 | swimming | swimming | swimming |

The first bold cell catches a tempting mistake. Changing `previous != dry`
to `previous == wading` sends a swimmer straight to dry at 0.08 m. Test all
three previous states at each threshold and the adjacent representable floats
on either side. Then try the [pond crossing](../tests/world_boundary_regression.cpp)
and [Knockwater banks](../tests/cavern_layout_tests.cpp). A crossing can
succeed with the wrong threshold.

### Keep the order of effects visible

Consider this synthetic C++ expression. Assume the three predicates return
`bool` and both actions return `void`.

```cpp
valid(id) && ready(id) && consume(id) ? confirm(id) : reject(id);
```

A reader can easily miss the write inside `consume`. One clearer form is

```cpp
if (!valid(id) || !ready(id)) {
    reject(id);
    return;
}
if (!consume(id)) {
    reject(id);
    return;
}
confirm(id);
```

This version assumes the original was the last operation in a void function.
If a shared cleanup step followed it, early returns could skip that step.
Moving `consume` into a local variable above the checks could also spend an
item before validation. Trace who writes, how often and on which paths.
A short conditional selecting between two values is often already clear.

### Use C++20 to expose the contract

| At review time | Ask for |
| --- | --- |
| `update(a, true, false, 120)` | Read the call aloud. Use a named operation, enum or existing options type if the flags change policy. Distinguish ticks, milliseconds and hertz. |
| `auto result = ...` | Keep `auto` when the type is evident. Check whether copying a snapshot or borrowing with `const auto &` is intentional. A borrow may expire at the next mutation. |
| Callback captures a view or `this` | Identify what keeps the referent alive until the last call. A span or string view carries no ownership. Prefer an owned snapshot for deferred work. |
| Cast near a buffer, count or file offset | Establish the input range and check arithmetic before allocation or narrowing. Casting a product after it overflowed is too late. |
| Shared pointer, flag or lock added to fix a race | Name the owner and the operation that synchronizes access. Use scoped resource ownership (RAII). Avoid calling unknown code while holding a lock. Shared lifetime alone cannot make a mutation safe. |
| Long lambda, template or chain of helpers | Name the invariant each step enforces. Keep related calculations together when splitting them would make the reader reconstruct state across files. |

Use the [local formatter](../.clang-format) on touched code. Prefer names that
match their scope. `x` works inside a three-line sampling loop. A value passed
to another subsystem may need `worldXCells` or `cameraXMeters`. Remove a comment
that narrates an increment. Keep the reason a generation can change without
a visible disconnect.

## Choose an abstraction

Ask which change the boundary makes local. David Parnas used this question
to separate modules by the decisions they conceal. It works even for a
function with one caller.

- **Extract a rule** when two paths must agree. A fix to partial loot claims
  should reach solo and hosted play together. Keep the decision in the game.
- **Keep similar code separate** when callers can legitimately disagree.
  A navigation map may omit a roof the distant renderer needs to draw.
  Sharing the sampling machinery can still make sense.
- **Remove a layer** when its only job is to forward every argument under a
  second name. First check for ownership, translation, instrumentation,
  compatibility, a platform boundary or an external caller.
- **Delay an extension point** when no present requirement needs it. A
  dispatch table of authored coefficients can express meaningful variation.
  A provider, factory and registry for a single constant need a better reason
  than a hypothetical second implementation.

A useful thought experiment is to change one rule on paper. Count the places
that must agree, then explain each one. A shader and its CPU data layout may
need coordinated changes. Three copies of one reward rule are three ways to
award the wrong amount.

## Challenge a cleanup

### The same condition at two different times

In the [lobby example](../examples/lobby.cpp), a successful
`LobbyHost::start()` queues a request. The client still waits for an agreed
snapshot. The [host](../engine/src/net_lobby.cpp) records the roster revision.
The next `pump()` processes incoming commands before `Impl::step` decides
whether that request can commit.

| Event | What is true |
| --- | --- |
| Alice and Bob are ready. The host requests a start. | The request refers to this revision. The starting roster is still unset. |
| Bob withdraws his vote before the next host step. | The previous readiness decision is stale. |
| The host processes the change. | The request returns `not_ready` from the pump. No starting roster is published. |

Keep validation across the time gap. A more precise review can still ask why
`step` checks `can_start()` immediately before `LobbySnapshot::begin` checks
it again. That is a **different** question. Check the [public API](../engine/include/birch/net_lobby.hpp),
other users of `begin`, error precedence and the independent revision check.
The [withdrawal test](../tests/net_lobby_tests.cpp) exercises a changed vote.
It cannot by itself prove which individual check rejected the request.

### Two heights for one coordinate

The [map](../app/world_map.hpp) requests navigation data. [Distant terrain](../engine/src/distant_terrain.cpp)
requests the exterior. Outdoors the heights can agree. In the laboratory at
`(x=90, z=54)`, navigation gives **11** and the exterior gives **35**, in
cells. Exact base reads find liquid at `y=10`, air at `11` and solid material
at `34`. A single `heightAt` replacing both calls can pass the outdoor test
and put the map on the roof.

Read [the paired tests](../tests/terrain_views_tests.cpp) together. Keep the
three query contracts. Preserve separate results for unavailable data, known
air and a coordinate outside the world.

### A long formula with a reason

[`axis_sample`](../engine/src/terrain_views.cpp) splits an extent into a
quotient and remainder to sample pixel centers. For the second of two columns,
the desired offset is the integer part of three quarters of the extent.
For a signed 64-bit extent of `9,223,372,036,854,775,807`, the result
`6,917,529,027,641,081,855` fits. Multiplying the extent by three first overflows.

Keep the longer calculation and its comment. To test a proposed replacement,
call `MapTileRequest{0, 0, INT64_MAX, 1, 2, 1}.cell_x(1)` directly. This is a
suggested arithmetic test. The existing rejected-tile test checks a different
contract, that an out-of-domain request never writes to its destination.

## Review a patch

A useful working definition of **AI slop** is code that looks finished but
leaves a maintainer to discover what it does, why it exists or whether it
works. Use these questions on any patch. A code smell starts an investigation.
It cannot establish who wrote the code.

| Suspicious change | How to investigate | Smallest useful response |
| --- | --- | --- |
| A setting saves and loads, yet the feature seems inert | Follow one non-default value to the operation in the shipped target. Compare requested and effective values. | Connect the real consumer in a feature fix, or remove an abandoned option once compatibility is understood. |
| A patch solves the issue twice | Explain what would fail without each hunk. Look for an earlier workaround still running beside the final fix. | Remove the superseded path after checking all callers, flags and builds. |
| A try/catch returns empty data or a retry loop never stops | Force an actual failure. Can the caller distinguish it from a successful empty result? Can the operation run twice? | Preserve the error and test the response. Changing a failure policy is a behavior change. |
| Type escape, invented switch or new dependency | Find the declaration in the pinned version. Follow registration, build inclusion and runtime use. | Prefer an existing typed operation. Check the boundary before deleting a conversion. |
| A helper accepts five policy flags | Sketch the meaningful combinations. Which callers require mutually exclusive rules? | Split independent decisions. Retain shared validation that must agree. |
| New interval, sleep, cache or polling loop | Identify the event it approximates, the invalidation rule, the work per frame and the upper bound. | Fix a missing signal or bound only with evidence. A cache can be warranted by a measured cost. |
| A test moved with the implementation | Run the previous assertion mentally against the new code. Look for reduced coverage, new skips or expected values computed by production code. | Use an independently chosen expected result and a nearby failure case. |
| Comments promise a guarantee the code cannot provide | Find the line enforcing it. Check older notes against the current path. | Correct the claim or report the missing behavior. Preserve useful history as dated evidence. |

### A passing test that rewards the wrong behavior

Synthetic contract. A negative count must leave the stored count unchanged.
The implementation clamps negatives to zero. A test that starts at zero and
expects zero passes under both implementations.

| Starting count | Input | Required result | A clamp produces |
| ---: | ---: | ---: | ---: |
| 0 | -1 | 0 | 0 |
| 7 | -1 | **7** | **0** |
| 7 | 0 | 0 | 0 |
| 7 | 3 | 3 | 3 |

The second row exposes the defect. The third catches an overcorrection that
rejects zero too. In a cleanup, report the defect separately. In an authorized
fix, start with those two cases and make the smallest change that passes both.
If rejection must emit no event, assert that separately. Final state alone
cannot tell you whether a write or notification occurred.

## Check the evidence

Choose the claim first. Then choose a check that could disprove it.

| Claim | Useful evidence | What remains open |
| --- | --- | --- |
| Easier to read, same behavior | Same inputs and results before and after, including errors, side effects and boundary values. Explain the decision a maintainer can now see. | Untested callers or build variants. |
| Safe under deferred work | Submit work, replace the owner or edit the column, then deliver the old result. Verify it cannot publish and that fresh work still can. | Untested interleavings, cancellation and shutdown. |
| Faster | Same build settings, hardware, route and workload across repeated runs. Compare p95, p99, worst frames, memory and queue depth. | CPU submission time cannot establish GPU execution time. A faster median can hide a worse hitch. |
| Works in a game | Exercise the actual input through authoritative state to feedback. Include rejection and an unchanged world or mode. | A headless test cannot establish legibility, sound or control feel. |
| Works after distribution | Check the extracted package from an unrelated directory and load the intended assets. | Local success cannot establish publication or a second machine's results. |

For the lobby and terrain examples, after [Windows setup](DEVELOPMENT.md),
run these from the existing checkout, stopping on failure.

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --parallel 1 --target terrain_views_tests net_lobby_tests birch_lobby_example
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^(TerrainViewsTest\.|net_lobby(_example)?$)' --no-tests=error --output-on-failure
```

Inspect the test names. A nonempty selection can still omit the one you
needed. Use [Development](DEVELOPMENT.md) for the full workflow, including
Fabric, and the [BitTitan checks](../games/bittitan/README.md#local-build-and-checks)
for that game. The default build skips BitTitan. Keep the existing Fabric
entry point and the canonical `build/windows-release/Release/` location.

**In review**, block a violated invariant, risk of losing work or a consequential
claim lacking essential evidence. Explain a readability improvement through a
specific maintenance task. Leave matters of taste optional. In the handoff,
identify what changed, the exact checks and results, and what remains untested.

## What the research changes

### Evidence about coding agents

These results suggest where to look. The samples, languages and evaluation
methods differ. None gives a defect rate for Birch or a way to identify an
author from their syntax.

| Source and scope | Observation | Review decision |
| --- | --- | --- |
| [Ehsani et al., MSR 2026, table 2](https://arxiv.org/html/2601.15195v1) | Of 600 sampled unmerged agent PRs, 562 were accessible. The authors classified 13 as setup without functional contribution and 228 as lacking meaningful review. | Follow changes to a working entry point. Closure alone says little about quality. |
| [Mathai et al., TRIM, 2026 preprint, figure 1 and RQ4](https://arxiv.org/html/2607.18161v1) | A SymPy repair spanning three files reduced to one line. Across a larger SWE-bench sample, minimization preserved 327 of 330 successful repairs. | Look for leftover experiments. The three regressions are a reason to verify deletions too. |
| [Wang, Pradel and Liu, ICSE 2026, tables 1 and 8](https://arxiv.org/html/2503.15223v2) | Across three tools, 68 of 877 patches accepted by SWE-bench Verified failed broader developer tests. Of 77 discrepancies separately inspected, 51 were inconclusive. | Run related tests beyond the narrow reproducer. Establish the expected behavior before calling a difference a bug. |
| [Yu et al., UTBoost, ACL 2025](https://aclanthology.org/2025.acl-long.189/) | Adding cases exposed 345 previously accepted patches on 36 SWE-bench tasks with insufficient tests. | Vary a boundary, starting state or order of events. Ask what the original test could never observe. |
| [Dinu et al., SmellBench, 2026 preprint, tables 2 and 7](https://arxiv.org/html/2605.07001v1) | In one Python project, expert review classified 41 of 65 architectural warnings as false positives. One cleanup cleared 31 warnings and introduced 140 more. These are detector results. | Check why the flagged design exists and review the surrounding dependencies after a change. |
| [Spracklen et al., USENIX Security 2025](https://www.usenix.org/conference/usenixsecurity25/presentation/spracklen) | In Python and JavaScript generation experiments, models suggested nonexistent packages. | Verify dependencies and actual APIs in the pinned build. Applying this check to C++ is an engineering precaution. |

### Engineering sources behind the questions

- **Where should this rule live?** David Parnas,
  [On the Criteria To Be Used in Decomposing Systems into Modules](https://www.cs.lafayette.edu/~gexia/cs301/resources/parnas.html)
  (1972), especially the conclusion on isolating difficult decisions.
- **How much should a name explain?** Rob Pike,
  [Notes on Programming in C](https://www.lysator.liu.se/c/pikestyle.html),
  sections on variable names, procedures and comments. Apply the reasoning
  about scope while following Birch's C++ conventions.
- **Should we generalize?** Martin Fowler's [Yagni](https://martinfowler.com/bliki/Yagni.html)
  explains the cost of carrying speculative features. Sandi Metz's
  [The Wrong Abstraction](https://sandimetz.com/blog/2016/1/20/the-wrong-abstraction)
  shows how combining similar code can force unrelated policies together.
- **Is this a bug fix?** Fowler's [Code Smell](https://martinfowler.com/bliki/CodeSmell.html)
  and [Definition of Refactoring](https://martinfowler.com/bliki/DefinitionOfRefactoring.html)
  separate a reason to investigate from a behavior-preserving change.
- **What can break during a rewrite?** The [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines)
  cover complex expressions, evaluation and narrowing (ES.40, ES.43, ES.46),
  resource ownership (R.1) and callbacks under locks (CP.22).
- **What earns a blocking review?** Google's [review guidance](https://google.github.io/eng-practices/review/reviewer/looking-for.html)
  distinguishes design and correctness concerns from style preferences.
  [Software Engineering at Google, chapter 12](https://abseil.io/resources/swe-book/html/ch12.html)
  explains how to test observable behavior and keep expected results independent.

### How the audit differs from common cleanup prompts

[Cursor's published cleanup prompt](https://github.com/cursor/plugins/blob/bcb1b6a7e2ff21ce0adcc5810bf5fbfb5879805a/cursor-team-kit/skills/deslop/SKILL.md)
identifies useful first-pass clues such as redundant commentary, unusual
defensive checks, type escapes and nesting. [Alice Moore's account at Builder](https://www.builder.io/blog/de-slop-ai-generated-codebase)
shows how satisfying a lint rule can leave a missing validation guarantee
untouched. Both are practitioner guidance.

The [companion audit](FIND_AND_REMOVE_AI_SLOP.md) asks for the actual base, a
real caller, an input that distinguishes competing interpretations and the
strongest reason to leave the code in place. A reviewer who can explain why
a suspicious guard must stay has done useful work.
