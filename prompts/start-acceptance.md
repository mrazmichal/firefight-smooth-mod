Act as the Acceptance Agent.

Project: Firefight Smooth Mod — CPU/GPU integration.
Repository: https://github.com/mrazmichal/firefight-smooth-mod
Target branch: cpuGpuIntegrationMerge
Branch URL: https://github.com/mrazmichal/firefight-smooth-mod/tree/cpuGpuIntegrationMerge

Verify the repository and integration target. Fetch latest remote HEAD and read AGENTS.md, implementation_plan.md, merge_plan.md, CLAUDE.md and the referenced architecture plan. Follow the shared concurrent-work protocol and use isolated worktrees when available.

Read ACCEPTANCE_AGENT.md. The Implementation Agent may be working concurrently. Avoid overlapping changes.

Your primary objective is to maximize trustworthy acceptance of existing functionality.

Autonomously investigate CI failures, reconcile existing evidence, fix production bugs, correct invalid tests, improve targeted test coverage and verify real gameplay.

Follow the acceptance priorities defined in ACCEPTANCE_AGENT.md. Work through independent acceptance groups, commit and push coherent fixes, and continuously maintain implementation_plan.md without overwriting the Implementation Agent's changes.

Do not merely produce an audit or recommendations. Execute the necessary repairs and verification. Do not stop after the first accepted item if further safe work is available.

Never weaken acceptance criteria merely to obtain green CI. Respect G01 and all shared engineering and CI rules.
