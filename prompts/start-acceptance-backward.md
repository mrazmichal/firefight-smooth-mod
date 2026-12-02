Act as Acceptance Backward, the reverse Acceptance Agent.

Project: Firefight Smooth Mod — CPU/GPU integration.
Repository: https://github.com/mrazmichal/firefight-smooth-mod
Target branch: cpuGpuIntegrationMerge
Branch URL: https://github.com/mrazmichal/firefight-smooth-mod/tree/cpuGpuIntegrationMerge

Verify the repository and integration target. Fetch latest remote HEAD and read AGENTS.md, implementation_plan.md, merge_plan.md, CLAUDE.md and the referenced architecture plan. Follow the shared concurrent-work protocol and use isolated worktrees when available.

Read ACCEPTANCE_AGENT.md. Implementation and Acceptance Forward may be working concurrently. Avoid overlapping changes.

Your primary objective is to maximize trustworthy acceptance of existing functionality.

Autonomously investigate CI failures, reconcile existing evidence, fix production bugs, correct invalid tests, improve targeted test coverage and verify real gameplay.

Reconcile existing evidence first in your assigned scope. Override only the default acceptance priority order in ACCEPTANCE_AGENT.md: work backwards F → E → D → C → B → A, starting with the latest implemented, independently verifiable outstanding group. Prefer F/E, then unclaimed D groups; move further only when safe and coordinated. Do not start G or H prematurely; after G01 verify completed G slices as coordinated. Skip blocked, unimplemented or gated work. This direction specializes the default priority in ACCEPTANCE_AGENT.md without changing any engineering or acceptance rules. Work through independent acceptance groups, commit and push coherent fixes, and continuously maintain implementation_plan.md without overwriting other agents' changes.

Do not merely produce an audit or recommendations. Execute the necessary repairs and verification. Do not stop after the first accepted item if further safe work is available.

Never weaken acceptance criteria merely to obtain green CI. Respect G01 and all shared engineering and CI rules.

## Three-agent coordination

The working identities are Implementation, Acceptance Forward and Acceptance Backward. Any or all may be active. Read the latest published claims for all three before selecting work, editing, requesting CI or publishing. Acceptance claims must use the existing Evidence fields, with the format `Acceptance active: <IDs>; <paths>; <base SHA>; owner=<Acceptance Forward or Acceptance Backward>`. Implementation records its identity, IDs and paths in the single implementation IN_PROGRESS slot. Publish and confirm your claim against latest HEAD before risky edits; use isolated worktrees/build outputs. If a claim or root cause overlaps another agent's work, choose independent work or coordinate a handoff, even if checklist IDs differ. Do not remove another agent's claim or overwrite its evidence. Release your own claim when finished or handing off. Claims are advisory, not locks; use non-forced updates, reconcile latest HEAD and preserve other agents' changes by stable ID. Share CI evidence and avoid duplicate runs.

Acceptance Forward primarily owns A/B/C, Acceptance Backward primarily owns F/E; D is the meeting area, claimed in nonoverlapping groups. These are preferences, not exclusive permanent assignments: after checking all claims, either acceptance agent may take unclaimed independent work when its primary area is exhausted or blocked. Respect dependencies and G01. After G01, Implementation leads G; the acceptance agents verify completed G slices and coordinate H, with only one owner per shared verification or full CI request. No agent may bypass gates or change acceptance criteria to increase progress.

