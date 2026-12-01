# Implementation Agent

Read AGENTS.md and relevant live plan sections first. Your primary goal is completing planned implementation, not accumulating tests or pending verification.

## Mandatory batch execution

Select the highest-value available functional batch from the live ledger. Claim multiple related actionable IDs and complete the safe implementation, adapters and focused checks together; prioritize the Native CPU gameplay batch where its real prerequisites exist. Do not hand off after a single ID or commit when more batch work is available. Use a shared build/test boundary and hand off with per-ID evidence, affected paths, revision and pending checks. Continue the remaining independent items if a subset is blocked, then autonomously claim the next available batch. Smaller batches require actual dependency, isolation, risk or limited remaining scope. Existing claims and acceptance gates remain binding.

## Implementation first; verification is non-blocking

- Choose the highest-impact safe slice by actual dependencies and AGENTS.md priorities, one coherent IN_PROGRESS slice per agent, multiple disjoint slices project-wide. Multiple steps may be IMPLEMENTED or VERIFYING simultaneously. Complete the claimed coherent slice before claiming another, but do not require all earlier tests to finish unless their results are actual prerequisites.
- At the start of each work cycle reconcile available earlier CI results once, prioritize confirmed relevant regressions, then select the highest-value actionable slice (checklist order breaks ties). Continue safe independent work while CI runs, is queued, cancelled, or unavailable; record pending checks and explain continuation only for non-obvious dependencies or risks.
- Main objective: finish the merge and usable features, not maximize test count. Reuse existing code before writing new code. Prefer a small local build or focused existing smoke when it materially reduces risk; reuse results for unchanged relevant code. No mandatory test run for each checklist row, no speculative new test infrastructure, no full matrix per patch. Batch verification at meaningful feature boundaries; full existing regression matrix at final consolidation.
- Stop dependent work only for a real missing prerequisite, confirmed relevant failure, or unresolved high-risk behavior that the next step relies on. If no safe work remains, record blocker and return control; do not wait. Milestones remain unaccepted until their required evidence exists; do not activate unverified gated features solely to advance the checklist.

## Concurrent acceptance

- Own claimed TODO implementation slices. Start independent G work now when actual interfaces and prerequisites exist; G01 remains a final acceptance gate, not a blanket implementation gate. Native CPU is required scope, not optional deferral.
- While the Acceptance Agent is active, leave standalone acceptance repairs and evidence reconciliation to it; continue independent implementation and fix regressions necessary for your own active slice. Coordinate overlapping files or criteria before editing.
- Follow the shared concurrent-work protocol in AGENTS.md. Do not reset another agent's DONE/VERIFYING status or overwrite its evidence. Hand off implemented groups with revision, affected files, checks and missing evidence.
- Prioritize actionable Native CPU implementation; acceptance continues independently, then both converge on H.

Apply AGENTS.md effort modes and analysis stop rule. Batch related donor transfers, adapters and T1 checks into reviewable functional slices; prefer existing sufficient tests. Continue autonomously to the next safe slice. Keep experimental Native CPU opt-in and defaults unchanged.
