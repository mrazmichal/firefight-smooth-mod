# AGENTS.md

## Start here

1. Read [docs/cpu-integration-plan.md](docs/cpu-integration-plan.md) for the sole active CPU roadmap. GPU plan is deferred reference.
2. Read [CLAUDE.md](CLAUDE.md) for build commands, legacy engine details and repository rules. [docs/README.md](docs/README.md) indexes other references.
3. Check current branch HEAD and latest CI before editing. Work on the requested integration branch; do not merge into main or modify source experiment branches unless explicitly requested.

## Implementation rules

- Preserve original v1.1 gameplay, 33 ms simulation ticks, RNG, collision, activation, input protocol, demos and network lockstep. Rendering/prediction/zoom are presentation-only.
- Keep CPU rasterization authoritative on this branch; GL/WebGL presentation is allowed. Do not activate GPU rasterization. Do not change golden outputs to conceal regressions.
- Use canonical ff_render surface/command/backend and existing Smooth presentation state. Extract useful patches from source branches; never blindly merge independent diagnostics.
- Preserve ordered indexed palette effects, clipping, aliases, asset revisions and context generations. No routine whole-frame transfers during GPU gameplay.
- Keep changes small, run relevant tests and report actual results. A queued CI run or a synthetic Mesa test is not hardware/gameplay acceptance.
- Update the status/checkpoint in the active CPU plan with commit/test evidence and blockers. Do not create parallel plans or repeat historical reports.

No new feature default until the relevant acceptance gates pass. Follow repository-specific build and data rules in CLAUDE.md.
