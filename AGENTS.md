# AGENTS.md

## Start here
1. Read [the active CPU + GPU merge plan](docs/cpu-gpu-integration-merge-plan.md). It supersedes both historical integration plans on this branch.
2. Read [CLAUDE.md](CLAUDE.md) for legacy engine, data and build rules; its old GPU plan link is historical here.
3. Work on cpuGpuIntegrationMerge only. Use pinned donor references in the active plan. Do not change main, source branches or deployments.

## Feature-first implementation
- Complete the first open feature in the ordered plan before starting the next. Reuse existing code, adapt missing donor semantics, write new code last.
- Preserve original v1.1 simulation, 33 ms ticks, RNG, collision, activation, input protocol, demos and multiplayer. Rendering/prediction/zoom are presentation-only.
- Keep CPU default and Node/headless CPU. Strict GPU must not silently fall back or upload stale CPU pixels.
- Use canonical ff_render and existing Smooth. Preserve indexed palette order, clipping, aliases, asset revisions and context generations. No routine GPU gameplay whole-frame transfers.
- Prefer coherent vertical feature slices over micro-commits. Compile and use existing focused smoke/gameplay checks; do not create new test infrastructure unless needed for a concrete blocker. Full existing regression matrix at final consolidation. Never hide failures or alter goldens to mask regressions.
- Record concise feature status, actual evidence and blockers in the active plan. Do not maintain competing task queues or append a per-commit diary.
- A feature is not finished merely because code exists or a replay-only override works. Provide ordinary usable opt-in where applicable; no default or deployment changes without explicit direction.
