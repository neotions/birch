# Birch Codex agents

Use these project-scoped roles from a Codex session opened on the existing Birch checkout. They are opt-in, not three mandatory agents on every task.

| Role | Use when | Handoff |
| --- | --- | --- |
| `birch_developer` | The behavior or fix is approved. | Patch, tests, build and live-play evidence. |
| `birch_researcher` | An architectural or performance decision still needs evidence. | Recommendation, sources, experiments, and acceptance criteria. |
| `birch_reviewer` | A material patch or design needs an independent check. | Findings, blockers, and unverified behavior. |

Example Codex prompt: “Have birch_developer implement this in the current checkout. Then have birch_reviewer independently review the diff against its acceptance criteria.”

Developer is pinned to GPT-6.2 Sol xhigh. Researcher is pinned to GPT-6.2 Astra xhigh. Reviewer inherits model and effort from the parent or spawn request. Codex role instructions do not override the parent session's sandbox or approvals. To enforce read-only review, run it from a read-only parent session. No role creates worktrees or changes the canonical release path.

[Codex custom-agent schema](https://learn.chatgpt.com/docs/agent-configuration/subagents#custom-agents)
