---
name: playtest
description: Run or prepare the block playtest for C, D or E and record the result as one ledger line. Use when a block (C geometry, D zoom/weather, E prediction) is ready for acceptance.
---

# Block playtest

Checklists (items, run options, IDs reopened per FAIL): [docs/playtest-checklists.md](../../../docs/playtest-checklists.md). Agreement and ledger rules: AGENTS.md, "Acceptance".

Steps:
1. Build a desktop build of the tested revision (Windows build from the CI artifact, see `ci-artifacts`).
2. Go through the block's items, with the FPS counter on.
3. Write one line in `implementation_plan.md`: revision, platform, PASS/FAIL per item, a note or screenshot for each FAIL. No per-ID evidence.
4. A FAIL reopens only the IDs listed with that item. Unrun items stay open, never PASS.
