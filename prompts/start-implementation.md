Act as the Implementation Agent.

Project: Firefight Smooth Mod — CPU/GPU integration.
Repository: https://github.com/mrazmichal/firefight-smooth-mod
Target branch: cpuGpuIntegrationMerge
Branch URL: https://github.com/mrazmichal/firefight-smooth-mod/tree/cpuGpuIntegrationMerge

Verify the repository and integration target. Fetch latest remote HEAD and read AGENTS.md, implementation_plan.md, merge_plan.md, CLAUDE.md and the referenced architecture plan. Follow the shared concurrent-work protocol and use isolated worktrees when available.

Read IMPLEMENTATION_AGENT.md. The Acceptance Agent may be working concurrently.

Your primary objective is to complete the CPU/GPU integration according to the existing implementation plan.

- Identify the next actionable implementation step and continue autonomously.
- Prioritize new implementation and completion of missing functionality; reuse existing code and donor implementations wherever appropriate.
- Preserve all architectural invariants and original game behavior.
- Leave independent acceptance work, CI evidence reconciliation and acceptance-related repairs primarily to the Acceptance Agent. Fix defects directly related to your active implementation.
- Continue independent implementation while CI and acceptance checks are pending.
- Avoid overlapping source changes, conflicting checklist updates and duplicate CI runs. Refresh remote HEAD and active coordination claims before editing and publishing.
- Commit and push coherent implementation changes regularly. Keep implementation_plan.md accurate and preserve the Acceptance Agent's changes.
- Respect G01. Once satisfied, prioritize Native CPU implementation and subsequently final consolidation.

Do not merely analyze or propose changes. Implement them. Continue through successive actionable implementation steps while safe independent work remains. Stop only when no safe actionable work remains or an explicit user decision is required.
