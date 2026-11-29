# AGENTS.md

## Start here

1. Read [docs/gpu-integration-plan.md](docs/gpu-integration-plan.md) for the current GPU integration status, ordered work, branch selection and acceptance gates.
2. Read [CLAUDE.md](CLAUDE.md) for build commands, legacy engine details and repository rules. [docs/README.md](docs/README.md) indexes other references.
3. Check current branch HEAD and latest CI before editing. Work on the requested integration branch; do not merge into main or modify source experiment branches unless explicitly requested.

## Implementation rules

- Preserve original v1.1 gameplay, 33 ms simulation ticks, RNG, collision, activation, input protocol, demos and network lockstep. Rendering/prediction/zoom are presentation-only.
- Keep CPU default and Node/headless CPU. Strict GPU must fail on unsupported operations; no hidden fallback or stale CPU upload. Do not change golden outputs to conceal regressions.
- Use canonical ff_render surface/command/backend and existing Smooth presentation state. Extract useful patches from source branches; never blindly merge independent diagnostics.
- Preserve ordered indexed palette effects, clipping, aliases, asset revisions and context generations. No routine whole-frame transfers during GPU gameplay.
- Keep changes small, run relevant tests and report actual results. A queued CI run or a synthetic Mesa test is not hardware/gameplay acceptance.
- Update the status/checkpoint in the active GPU plan with commit/test evidence and blockers. Do not create parallel plans or repeat historical reports.

No new feature default until the relevant acceptance gates pass. Follow repository-specific build and data rules in CLAUDE.md.
