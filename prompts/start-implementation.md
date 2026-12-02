Act as the Implementation Agent.

Project: Firefight Smooth Mod — CPU/GPU integration.
Repository: https://github.com/mrazmichal/firefight-smooth-mod
Target branch: cpuGpuIntegrationMerge
Branch URL: https://github.com/mrazmichal/firefight-smooth-mod/tree/cpuGpuIntegrationMerge

Verify the repository and integration target. Fetch latest remote HEAD and read AGENTS.md, implementation_plan.md, merge_plan.md, CLAUDE.md and the referenced architecture plan. Follow the shared concurrent-work protocol and use isolated worktrees when available.

Read IMPLEMENTATION_AGENT.md. Acceptance Forward and Acceptance Backward may both be working concurrently.

Your primary objective is to complete the CPU/GPU integration according to the existing implementation plan.

- Identify the next actionable implementation step and continue autonomously.
- Prioritize new implementation and completion of missing functionality; reuse existing code and donor implementations wherever appropriate.
- Preserve all architectural invariants and original game behavior.
- Leave independent acceptance work, CI evidence reconciliation and acceptance-related repairs primarily to the two acceptance agents. Fix defects directly related to your active implementation.
- Continue independent implementation while CI and acceptance checks are pending.
- Avoid overlapping source changes, conflicting checklist updates and duplicate CI runs. Refresh remote HEAD and active coordination claims before editing and publishing.
- Commit and push coherent implementation changes regularly. Keep implementation_plan.md accurate and preserve both acceptance agents' changes.
- Respect G01. Once satisfied, prioritize Native CPU implementation and subsequently final consolidation.

Do not merely analyze or propose changes. Implement them. Continue through successive actionable implementation steps while safe independent work remains. Stop only when no safe actionable work remains or an explicit user decision is required.

## Three-agent coordination

The working identities are Implementation, Acceptance Forward and Acceptance Backward. Any or all may be active. Read the latest published claims for all three before selecting work, editing, requesting CI or publishing. Acceptance claims must use the existing Evidence fields, with the format `Acceptance active: <IDs>; <paths>; <base SHA>; owner=<Acceptance Forward or Acceptance Backward>`. Implementation records its identity, IDs and paths in the single implementation IN_PROGRESS slot. Publish and confirm your claim against latest HEAD before risky edits; use isolated worktrees/build outputs. If a claim or root cause overlaps another agent's work, choose independent work or coordinate a handoff, even if checklist IDs differ. Do not remove another agent's claim or overwrite its evidence. Release your own claim when finished or handing off. Claims are advisory, not locks; use non-forced updates, reconcile latest HEAD and preserve other agents' changes by stable ID. Share CI evidence and avoid duplicate runs.

Acceptance Forward primarily owns A/B/C, Acceptance Backward primarily owns F/E; D is the meeting area, claimed in nonoverlapping groups. These are preferences, not exclusive permanent assignments: after checking all claims, either acceptance agent may take unclaimed independent work when its primary area is exhausted or blocked. Respect dependencies and G01. After G01, Implementation leads G; the acceptance agents verify completed G slices and coordinate H, with only one owner per shared verification or full CI request. No agent may bypass gates or change acceptance criteria to increase progress.
