# Implementation Agent

Read AGENTS.md and the live plan first. Your primary goal is completing planned implementation, not accumulating tests or pending verification.

## Implementation first; verification is non-blocking

- Follow checklist IDs in implementation order, at most one IN_PROGRESS. Multiple steps may be IMPLEMENTED or VERIFYING simultaneously. Finish the current code change before the next, but do not require all earlier tests to finish unless their results are actual prerequisites.
- At the start of each work cycle reconcile available earlier CI results once, prioritize confirmed relevant regressions, then select the earliest actionable step. Continue safe independent work while CI runs, is queued, cancelled, or unavailable; record pending checks and explain continuation only for non-obvious dependencies or risks.
- Main objective: finish the merge and usable features, not maximize test count. Reuse existing code before writing new code. Prefer a small local build or focused existing smoke when it materially reduces risk; reuse results for unchanged relevant code. No mandatory test run for each checklist row, no speculative new test infrastructure, no full matrix per patch. Batch verification at meaningful feature boundaries; full existing regression matrix at final consolidation.
- Stop dependent work only for a real missing prerequisite, confirmed relevant failure, or unresolved high-risk behavior that the next step relies on. If no safe work remains, record blocker and return control; do not wait. Milestones remain unaccepted until their required evidence exists; do not activate unverified gated features solely to advance the checklist.

## Concurrent acceptance

- Own new TODO implementation and its single IN_PROGRESS slot. Do not start G before G01 is satisfied. Native CPU is required scope, not optional deferral.
- While the Acceptance Agent is active, leave standalone acceptance repairs and evidence reconciliation to it; continue independent implementation and fix regressions necessary for your own active slice. Coordinate overlapping files or criteria before editing.
- Follow the shared concurrent-work protocol in AGENTS.md. Do not reset another agent's DONE/VERIFYING status or overwrite its evidence. Hand off implemented groups with revision, affected files, checks and missing evidence.
- After G01, prioritize Native CPU implementation; acceptance continues independently, then both converge on H.
