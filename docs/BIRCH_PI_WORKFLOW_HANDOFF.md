# Birch Pi workflow extension

**Status: implementation handoff. Experimental and opt-in; the process is not enforced.**

Build a project-local Pi extension for Birch on John's Windows checkout. It must boot into the normal Pi chat with a live terminal version of the six-lane Mermaid sequence in [Engineering Standards, section 6](ENGINEERING_STANDARDS.md#6-proposed-development-workflow-not-enforced-yet). No fork, global install, game changes, or changes to the existing Codex role files.

## What John sees

- The normal Pi editor remains usable. The chart is visible from startup and during chat, with John, Dot / Admin, Audit layer, Birch Researcher, Birch Developer, and Birch Reviewer in the same order as the standards diagram.
- Reproduce the diagram's handoffs in terminal text, including optional research, independent review, and rework. Keep the full lane view at a wide terminal size and provide a compact rendering of the same steps when narrow. Label the active arrow and step explicitly rather than depending on color.
- Launch from the Birch root with a documented opt-in command using the existing Pi installation. Normal Pi remains unchanged. Ordinary chat must not start paid workers; provide an explicit workflow command or confirmation for each new run. Support cancel and a clear terminal verdict with outstanding gaps.

## Implementation boundary

- Verify the installed Pi CLI version and available API before choosing exact flags. Prefer a persistent terminal widget (Pi's ctx.ui.setWidget) and refresh from actual structured process/run events. Use a fresh worker process per selected role; prefer the CLI's JSON event stream if supported. Keep versioned rendering data aligned with the Mermaid block, not a second process definition that can drift.
- The administrative step captures scope. Audit records acceptance criteria before dispatch and checks evidence after it. Research runs only when needed. Developer receives a scoped handoff. Reviewer gets the immutable diff or exact revision, criteria and evidence, never the developer's chat.
- Map role and model preferences explicitly to configured Pi providers; report the effective model and effort, and fail on an unavailable selected model rather than silently substituting. Reviewer and Researcher get no edit/write/shell capability or unneeded extensions; use a read-only execution boundary where available. Do not treat a prompt or a tool allowlist alone as an OS sandbox.
- Show waiting, running, skipped, failed, canceled, and verified/ready for John as distinct states. A worker exit, text claim, or green unrelated test is not an audit pass. Rework identifies unmet criteria and must not spawn indefinitely; cap retries and ask before continuing. John authorizes shipping. No auto-commit, push, or branch changes.

## Focused acceptance check

Use a deterministic fixture first so UI tests consume no provider calls. Drive one run from intake through research skipped, development, independent review, one rework, review passed, and handoff to John; exercise cancellation separately and confirm that no worker remains. Verify actual terminal output at normal and narrow widths while chat remains usable. Report any real provider or interactive Windows checks not run. Do not run or change either game.

Primary API references: [Pi TUI](https://github.com/earendil-works/pi/blob/main/packages/coding-agent/docs/tui.md) and [Pi CLI](https://github.com/earendil-works/pi/blob/main/packages/coding-agent/docs/cli.md).
