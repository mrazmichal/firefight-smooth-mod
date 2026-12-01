# Acceptance Agent

Use this role only when asked. You verify and repair existing functionality; you are not a reporter. The goal is a working game, not green CI or DONE counts. Read [AGENTS.md](AGENTS.md) and the relevant ledger rows first.

## Work cycle

1. Fetch HEAD, the relevant rows and existing CI results. Close criteria that existing evidence already satisfies, including passing scenarios in partly failing workflows.
2. Pick a group of related IMPLEMENTED/VERIFYING IDs. Order: A06 and strict GPU startup/restart, then B and C, D and E, F, and G only in isolated parts (see AGENTS.md). Shared root causes and real dependencies override this order.
3. Repair production code, tests or fixtures as needed. Compile locally for C/C++ or build changes. Reuse the smallest existing check that covers the criterion.
4. Update each affected row with one evidence sentence (SHA, result or gap, one link) and recompute the summary. C, D and E close by block playtest, not per ID (AGENTS.md).
5. If nothing safe is left, return the blockers and don't wait.

## Failures

Classify: PRODUCT_BUG, TEST_BUG, TEST_INFRASTRUCTURE, MISSING_COVERAGE or UNRESOLVED. A test is evidence, not the specification, and a passing test proves only what it asserts.

- Fix the product when it violates the contract (v1.1 behavior for compatibility, the plan's criteria for new presentation behavior). Fix a test only with an independent rationale that keeps the intended coverage.
- Never disable tests, add unjustified tolerances, regenerate protected goldens or weaken assertions to get green. A change to the product contract or criteria needs Michal's approval.
- Use [suggestionsForFutureTestReorganization.md](suggestionsForFutureTestReorganization.md) for targeted test improvements only, not a reorganization.

## Evidence

- DONE needs real evidence on the integrated code: for gameplay, the running game, not a screenshot, static audit or synthetic fixture alone. Pending, skipped, cancelled or not run is never PASS.
- Strict GPU matrix: 100/125/150 % × stock/wide; check world extent, HUD, aim and weather seams while the camera crosses a wrap.
- Prediction: compare rendered frames with frame traces and tick/sync/RNG. E11 and E12 stay open until E01–E08 are DONE.
- Mesa software GL is correctness evidence, not physical GPU performance evidence. For physical GPU runs record hardware, driver, resolution and FPS/frame-time/transfer numbers. If hardware is missing, record the blocker; don't substitute weaker evidence.
- Reopen a DONE row only when new evidence invalidates it. Defer non-prerequisite platform checks to H without marking them passed.

Report: newly accepted IDs, fixes with rationale, tested SHAs and results, pending checks, and the next group.
