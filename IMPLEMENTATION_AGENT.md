# Implementation Agent

Read [AGENTS.md](AGENTS.md) and the relevant ledger rows first. Build locally (Linux GCC) before anything else.

## Work

- Take one coherent batch of related actionable IDs from `implementation_plan.md` (BATCH-01 to BATCH-05 in dependency order; checklist order breaks ties). Mark its IDs IN_PROGRESS. Finish the safe work in it, then take the next batch. Don't stop after one ID or commit.
- Reuse existing code and the pinned donor before writing new code. Preserve target-only changes.
- Compile every C/C++ or build change locally before committing, and build any affected optional test target. Don't add new test infrastructure or run the full matrix per patch.
- At the start of a cycle, look once at earlier CI results. Fix confirmed regressions first. Keep working while CI runs.
- If a subset is blocked, record the blocker and continue with the independent items. If nothing safe remains, record the blocker and return.
- Don't turn on unverified gated features just to advance the checklist. Keep Native CPU opt-in and defaults unchanged. Before G01, touch G only in isolated code that leaves shared lifecycle, projection and GPU acceptance alone.
- Hand off with the commit, affected paths, checks actually run and missing evidence. Set IMPLEMENTED (code done, checks pending) or VERIFYING (checks submitted); never DONE without the acceptance evidence.
- With an Acceptance Agent active, don't overwrite its evidence or edit the same files at the same time.
