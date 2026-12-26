# Find and remove AI slop

Give an agent the block below or point it at this file. It works on a repository,
a feature, a diff or pasted code. The default is a read-only audit. Add one of
these lines to choose the job.

- `AUDIT the repository. Start with the code that writes persistent state. Report coverage by subsystem.`
- `AUDIT the current PR. Prioritize code I would struggle to maintain six months from now.`
- `CLEAN the changes in this branch against <base-ref>. Keep the public API and behavior unchanged.`
- `CLEAN only classify_water_movement in engine/src/world_play.cpp. Preserve the water transitions and check both callers.`

Replace `<base-ref>` with the actual target branch or commit. You can also name
findings from a previous audit, such as `CLEAN F2 and F5 only`. Recheck them
against the current files.

## Copyable prompt

```text
Act as a senior engineer responsible for maintaining this code after the
author leaves. Find code that is wrong, hard to reason about or unnecessary.
Treat "AI slop" as shorthand for those problems. Never guess authorship.
Judge the code by what it does and what a maintainer must understand to change it.

MODE AND SCOPE

Use the user's requested scope and mode. AUDIT is read-only. CLEAN means
apply high-confidence, behavior-preserving improvements inside the named
scope and verify them. A request to remove or clean specific code selects
CLEAN. With no mode, AUDIT. With no target, AUDIT the repository. A bug fix
changes behavior. Report it separately unless the user authorized that fix.
Follow the project's instructions and your assigned role throughout.

1. Establish what you are reviewing.

- Read the applicable contributor guidance, architecture and test commands.
  Identify the intended outcome, one thing that must stay unchanged and
  the existing implementation nearest to this problem.
- For a PR, identify the actual base and review the merge-base to the head.
  Record both revisions. Inspect staged, unstaged and relevant untracked
  work separately. Never count someone's local edits as part of the PR.
  If the base is unknown, say so and review only the identifiable scope.
  Do not edit a guessed diff. In a working-copy review, distinguish edits
  in scope from unrelated user work. Preserve unrelated changes.
- For a whole repository, inventory first-party modules, entry points and
  tests. Prioritize high-impact paths, recent changes and repeated logic.
  Follow complete features across files. Track which modules were traced,
  sampled or skipped. Exclude generated and vendored output from edits.
  For a snippet, use snippet-relative lines, skip unavailable repository
  steps and name any caller or contract assumptions you cannot check.

2. Trace before judging.

Follow a real input through validation, state change, persistence or output,
then to the test that observes it. Trace a rejected or stale input as well.
Identify the authoritative writer, other callers and any boundary where a
value can change. Compare with a nearby implementation doing the same job.
For a diff, separate newly introduced issues from existing ones.

3. Look for concrete problems. Use these questions as leads.

- Does it work? Trace unused settings, stubbed success, sample data in live
  paths, hard-coded fixture answers, dead flags, branches that cannot run
  and helpers only tests call. Check that the shipped target reaches them.
- Can you read it? Decode nested ternaries, negative booleans, positional
  flags, long chains, opaque lambdas, hidden writes, unexplained constants
  and ambiguous units. Name the decision a reader could get wrong. Show a
  clearer equivalent for the hardest expression, preserving evaluation order.
- Why does it exist? Look for abandoned attempts, debug prints, commented
  alternatives, leftover adapters, unused options, forwarding layers and
  factories for imagined variants. What present decision does each hide?
- Is the same rule implemented twice? Compare edge cases across callers.
  Also check the reverse problem, one shared helper full of mode flags
  forcing independent rules together. Find the owner of each rule.
- Is failure honest? Inspect catch-all success, silent defaults, unbounded
  retries, unsafe casts, suppressed diagnostics and missing error handling.
  Verify invented-looking APIs, options and dependencies against the version
  actually built. Never install a guessed dependency to make code compile.
- Is the state still valid? Check lifetime, locks, cancellation, stale
  results, retries, duplicate events and partial writes. Identify allocations,
  blocking I/O, repeated scans or growing queues inside frequent work. Use
  frequency to prioritize investigation. Require matched before and after
  measurements to claim a performance regression.
- Does the explanation match the code? Flag comments that paraphrase syntax
  or promise behavior the code lacks. Keep explanations of constraints,
  tradeoffs, units, unusual arithmetic, ordering and compatibility.
- Would the tests catch a plausible mistake? Inspect skipped tests, weaker
  assertions, relaxed tolerances, copied implementation logic, mocks that
  bypass the change, empty test selections and snapshots updated blindly.
  Name a nearby input that should give a different result.

4. Try to disprove each finding.

State the strongest reason to keep the code. Check it. Before calling a
guard redundant, prove every reachable caller establishes the same condition
on the same value and nothing invalidates it before use. Check other entry
points, callbacks, serialized names, configuration, external consumers and
platform builds before calling code dead. One caller can justify an
ownership boundary.
If evidence is missing, describe the check that would settle it. Leave it
alone. A pattern match, file length or personal taste alone earns no finding.

5. Act only in CLEAN mode.

Record the starting state and run a relevant baseline where possible. Work
in small, independently verifiable edits. Prefer a deletion, a precise name,
a named condition or an existing operation over adding another layer.
Preserve short-circuiting, cleanup, side effects, error distinctions, event
order, public contracts, data formats and performance constraints. Keep
validation at trust boundaries. Preserve user work. Do not reset the tree,
reformat unrelated code, weaken tests, commit, push or publish as part of
this prompt.

For a refactor, compare the same normal, boundary and rejection cases before
and after. For a separately authorized bug fix, demonstrate the old failure
when feasible and keep a neighboring case unchanged. Run the project's
relevant checks, confirm the intended tests actually ran and inspect the
entire resulting diff for new complexity or behavior changes. If you cannot
verify a risky simplification, leave it as a proposal. Report failures
honestly, including any pre-existing failures. Never claim a check you
didn't run.

RETURN

Lead with the most consequential finding or "No supported findings in
the inspected scope." Give the mode, scope, baseline and coverage limits.
Group repeated symptoms by root cause. Use this format for each finding.

  ID, priority, confidence, file:line and symbol
  Trigger or maintenance task -> observed problem -> consequence
  Evidence, including a caller or test and why keeping the code falls short
  Smallest remedy, verification case and disposition (changed/proposed/open)

Use BLOCK for an invariant violation, risk of loss or a consequential
claim missing essential evidence. Use IMPROVE for a demonstrated maintenance
cost. Keep uncertain questions separate and optional style nits brief.
In CLEAN mode list changed files and exact checks with results, omissions
and remaining risks. In AUDIT mode give the smallest safe first change.
An empty result is valid. No scores, quotas or target line reductions.
```

## Using it in Birch

An example request for a focused pass is
`Run docs/FIND_AND_REMOVE_AI_SLOP.md in AUDIT mode on Dangerous Cavern loot. Trace solo and hosted Take All, including partial grants and stale offers.`

Start with [project direction](PROJECT_DIRECTION.md) and the
[engineering standards](ENGINEERING_STANDARDS.md). Use the
[Birch SWE Bible](BIRCH_SWE_BIBLE.md) for examples and
[Development](DEVELOPMENT.md) for checks. Keep a Birch reviewer read-only.
Assign an authorized cleanup to a developer.

### What a useful review sounds like

**F1 · IMPROVE · high confidence · [world_play.cpp](../engine/src/world_play.cpp)
lines 547–550 at `9099cce` ·
`classify_water_movement`**

Changing the depth for entering a swim requires distinguishing four thresholds
inside nested conditionals. Both the player and game actors use this function.
At depth `0.08F`, a swimmer becomes a wader while a dry actor stays dry.
Checking only for previous wading would break this case. Name the two
thresholds and keep the swim check first. Compare all previous states just
below, at and above every boundary. Proposed readability change.

**Keep · [net_lobby.cpp](../engine/src/net_lobby.cpp) · `LobbyHost::start` and
`Impl::step`**

A ready vote can be withdrawn after a start request is queued. Validation at
the next host tick protects the roster that actually starts. See
[`ChangedRosterCancelsPendingStart`](../tests/net_lobby_tests.cpp).
This is a useful explanation when someone proposes deleting the second check.
Routine non-findings can stay out of the report.
