# AGENTS.md

Full former rules: [docs/agents-reference.md](docs/agents-reference.md) (read only on demand). Roles: [IMPLEMENTATION_AGENT.md](IMPLEMENTATION_AGENT.md) (default), [ACCEPTANCE_AGENT.md](ACCEPTANCE_AGENT.md) (only when asked).

## Rules

1. Work only on `cpuGpuIntegrationMerge` (donor `6396392`, ancestor `df3491a`). No changes to `main`, donor, defaults, deployment or goldens without Michal's explicit approval. No wholesale merge, no force-push; on a rejected push, fetch and reapply only your changes.
2. Keep the v1.1 simulation: 33 ms ticks, RNG, collisions, input protocol, demos, multiplayer. Rendering, prediction and zoom are presentation only. CPU stays the default; strict GPU never falls back silently.
3. Build locally before committing C/C++ or build changes (`cmake --preset linux-gcc`, `cmake --build --preset linux-gcc-release`). Docs-only changes need no build.
4. A failing test is evidence, not proof of a bug: classify it (code regression, stale test, infrastructure) before acting. Never weaken assertions, change goldens or disable tests to get green.
5. Work in functional batches from `implementation_plan.md`, autonomously, until a real blocker. Stop on a timing, determinism or network problem and describe it.

## Acceptance (agreed by Michal, 2026-12-01)

- C, D and E close with one playtest per block ([docs/playtest-checklists.md](docs/playtest-checklists.md)). Only the block state is kept in the ledger, not per-ID evidence.
- Camera, replay and geometry are checked by deterministic replay screenshot diffs in CI.
- Other IDs keep one Evidence sentence (up to 50 words: SHA, result or gap, one link). Unavailable checks stay open, never PASS.

## CI

- Day to day: `[ci]` in the commit message (Linux GCC build, CTest, GL smoke) and the standalone fixtures. Gameplay lifecycle suite: `[ci-gameplay]`. `[ci-windows]`, `[ci-macos]`, `[ci-web]` only for a specific risk.
- Render parity is mandatory only in pairs: Legacy CPU = Strict GPU and Native CPU = Native GPU (byte-exact, smooth 0/1/2); Native GPU vs Legacy CPU is informational, 1 px tolerance on object edges.
- `[full-ci]` (all platforms) once, before the merge (H04). `[gpu-parity]`, `[gpu-browser]`, `[gpu-zoom]` only at a feature boundary.
- Don't poll or sleep on CI, don't dispatch duplicates, don't cancel others' runs. Web previews are throttled to one per 20 minutes.
- Before requesting CI, check recent runs for the same SHA and reuse valid evidence.
- Windows and web builds come from CI artifacts, not local builds (`windows-cpuGpuIntegrationMerge` needs `[ci-windows]`, `web-cpuGpuIntegrationMerge` needs `[ci-web]`; 14 days): `gh run list -b cpuGpuIntegrationMerge -w CI -L 5`, then `gh run download <run-id> -n <artifact> -D <dir>`.
- Local replay diff, one PASS/FAIL (same as CI): `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GAMEPLAY_TEST=ON && cmake --build --preset linux-gcc-release && LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_(title|demo_level1)_parity$' --output-on-failure`.

## Ledger

- Before pushing, fetch and rebase; merge by stable ID so other threads' edits survive. Update only the rows you changed and recompute the counts.
- Ledger-only commits only for a real status change. No progress diaries.
