# Suggestions for Future Test Reorganization

## Scope and timing

After completing the CPU/GPU integration merge and its required acceptance checks, consider a dedicated Test Suite Consolidation phase. This is a future proposal, not an active task list or a prerequisite for the current merge. Do not rewrite the entire test suite: preserve valuable regression coverage and reorganize incrementally.

The objective is to protect actual game behavior, not to preserve a particular engine implementation. Reduce maintenance overhead and CI cost without reducing confidence in correctness.

## Priorities

- **Audit all tests:** identify their actual value, coverage, and the regressions they can detect.
- **Validate test effectiveness:** use targeted mutation testing to demonstrate that tests detect realistic defects and preserve this capability during consolidation.
- **Remove unnecessary duplication:** preserve coverage while reducing repeated work. Keep checks that provide distinct compiler, sanitizer, platform or backend coverage.
- **Refactor unclear tests:** use named scenarios and actionable failure messages instead of unexplained numeric exit codes.
- **Test the real game:** menus, missions, camera movement, zoom, effects and multiplayer, using actual gameplay and rendered output.
- **Performance testing:** measure FPS, frame times, memory usage and CPU/GPU transfers on real GPU hardware, not just software Mesa.
- **Optimize test duration:** measure individual tests and identify and eliminate bottlenecks.

## Test categories

| Category | Purpose | Indicative duration |
| --- | --- | --- |
| Unit | Mathematics, geometry, cache, individual components | Seconds |
| Smoke | Game startup, menu, loading a mission | 1–2 minutes |
| Integration | Component interactions, CPU/GPU, multiplayer | 2–10 minutes |
| Visual | Sprites, camera, zoom, interpolation, graphical artifacts | 2–10 minutes |
| Regression | Original game compatibility, replays, simulation determinism | As required |
| Performance | FPS, frame times, memory, CPU/GPU transfers | As required |

Durations are goals, not measured baselines or hard acceptance limits. Categories can overlap; use CTest labels where useful rather than duplicating tests.

## Infrastructure and organization

- Prefer CTest as the common entry point for automated correctness tests, including existing Python and CMake scripts where practical. Keep standalone hardware benchmarks where appropriate.
- Share helpers for launching the game, configuring backends, running replays, capturing frames, comparing results and collecting diagnostics.
- Consolidate duplicated Python, CMake and C++ logic only where it serves the same purpose.
- Split large test files into named, focused scenarios; report expected and actual values and relevant context on failure.
- Reuse the existing infrastructure before introducing dependencies or a new framework.

Suggested directory layout (adapt to actual needs, not a mandatory file migration):

    tests/
      unit/          # Isolated components
      smoke/         # Basic game functionality
      integration/   # Component interactions
      visual/        # Rendering correctness
      regression/    # Compatibility and determinism
      performance/   # Performance and efficiency
      fixtures/      # Shared test data and replays
      golden/        # Reference results
      common/        # Shared test infrastructure

## Audit criteria

For each existing test, identify:
- The behavior or invariant it protects and the realistic defect it can catch.
- Whether another test provides equivalent coverage, including platform and backend differences.
- Whether it tests an externally meaningful contract or unnecessarily depends on implementation details.
- Its runtime, reliability, dependencies and diagnostic quality.

Then decide whether to retain, consolidate, refactor or remove it. Remove a test only when its intended coverage is demonstrably redundant or replaced. Preserve original v1.1 simulation, replay, multiplayer and input compatibility, CPU/GPU parity, rendering invariants and transfer constraints. Do not weaken assertions, change goldens or disable checks merely to obtain green CI.

## Targeted mutation testing (high priority)

Verify that the test suite detects realistic defects, rather than relying on passing tests or code coverage alone. Start with a small set of targeted mutations (roughly 10–20) using existing infrastructure; a dedicated mutation testing framework is not required.

Representative mutations should include:

- Disable interpolation or use an incorrect interpolation phase; motion and presentation tests should detect the resulting regression.
- Offset terrain or sprite placement, or break mouse coordinate mapping at non-default zoom; geometry, visual or input tests should fail.
- Modify simulation state or RNG during rendering; determinism and replay tests should fail.
- Force a silent GPU-to-CPU fallback or an unexpected full-frame upload/readback; strict backend and transfer checks should fail.
- Omit a projectile or effect from rendering, retain stale state across mission restart, or truncate a replay/capture sequence; the corresponding gameplay, lifecycle or completeness checks should fail.

Run the unmodified baseline first, then introduce one mutation at a time in an isolated temporary worktree or build. Run the relevant tests and confirm that failures are attributable to the intended defect, not compilation errors, unrelated timeouts or infrastructure failures. Record the mutation, expected detecting tests, actual outcome and diagnostic quality. Distinguish detected, surviving, equivalent and invalid mutations; investigate meaningful survivors and strengthen or add focused regression tests.

Repeat the representative mutations before and after consolidating tests to demonstrate that defect-detection capability is preserved. Keep goldens unchanged and remove all temporary mutations afterwards. Prefer focused, on-demand execution during the future consolidation phase rather than adding an expensive mutation matrix to every CI run. Use the results to prioritize improvements, not to enforce an arbitrary mutation-score target.

## Real gameplay and performance

Exercise actual game startup, menus, mission loading, unit movement, firing, explosions, camera movement, zoom, mission restart and multiplayer. Use deterministic inputs or existing replays when practical; verify both simulation state and rendered frames. Check smooth motion across successive frames, not only isolated screenshots. Keep synthetic fixtures and test-tool self-tests separate from actual gameplay evidence.

Use exact comparisons for deterministic contracts where appropriate; any visual tolerance must have a documented rationale. Measure frame-time distributions (median, p95 and p99), FPS, memory usage and transfer counters on representative physical GPUs and record hardware, driver, resolution and configuration. Software rendering remains useful for correctness but is not evidence of physical GPU performance.

## Execution and completion

1. Establish an inventory and baseline: coverage, runtime, recurring failures, flakiness and duplicated checks.
2. Define categories and common helpers; migrate in small batches without changing production behavior.
3. Compare coverage and timings before and after each meaningful batch; use representative targeted mutations to verify equivalent detection of known regressions where practical.
4. Add missing real-game and hardware checks where justified by risk.
5. Run the existing full regression matrix and compare results against the baseline before accepting consolidation.

Retain the current CI and web-preview cadence described in AGENTS.md unless explicitly authorized to change it: focused automatic fixtures, targeted acceptance checks at coherent feature boundaries, independent non-cancelling CI runs, and full CI at final consolidation. Do not make every commit trigger the full suite. This proposal should not interrupt current integration work or create a competing implementation ledger.
