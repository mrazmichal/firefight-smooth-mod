# Documentation index

## Start here

- [AGENTS.md](../AGENTS.md) — current agent workflow and invariants.
- [Implementation plan](../implementation_plan.md) — **single live execution checklist and progress ledger**.
- [Ledger archive](ledger-archive.md) — DONE rows moved out of the live ledger, unchanged.
- [Merge plan](../merge_plan.md) — donor extraction strategy.
- [Test reorganization suggestions](test-reorganization-suggestions.md) — future proposal, not an active task list.
- [CPU + GPU architecture plan](cpu-gpu-integration-merge-plan.md) — architecture and milestone acceptance.
- [GPU integration plan](gpu-integration-plan.md) — historical GPU reference, not an active task queue.
- [CLAUDE.md](../CLAUDE.md) — short always-loaded guidance and a map of the repo; details in [claude-reference.md](claude-reference.md).
- [Render/gameplay extraction checklist](render-gameplay-extraction.md) — reference inventory of gameplay mutations and render paths; not a competing roadmap.

## Renderer configuration

See the [public README](../README.md) for the existing renderer switches, Native CPU opt-in, SDL/OpenGL presentation and restrictions. Native CPU mission lifecycle and visual parity remain under validation; the implementation plan is authoritative for acceptance. No additional renderer preference is introduced.

## Port and original game references

- [Porting](porting.md) — provenance, build, data, sprites and music.
- [Claude reference](claude-reference.md) — full technical reference moved out of CLAUDE.md (build, engine, game, data).
- [Porting plan](porting-plan.md) — historical port phases and decisions, valuable regression context.
- [Level format](level-format.md) — original data format.
- [Original archive](original-archive.md) — preservation and reference executable details.
- [macOS](macos.md) — platform-specific testing.
- [Public README](../README.md) — game, controls, building and credits.

## Historical material

The following duplicate plans/reports were removed from the active tree during consolidation. Their complete original text is retained in Git at [c83ae5d](https://github.com/mrazmichal/firefight-smooth-mod/tree/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs). These are historical evidence, not instructions to implement competing renderers. The active plan supersedes their task order and status but preserves acceptance requirements.

- [gpu-integration-audit.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpu-integration-audit.md)
- [gpu-integration-checkpoint.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpu-integration-checkpoint.md)
- [gpu-renderer-plan.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpu-renderer-plan.md)
- [gpuConversion1-report.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpuConversion1-report.md)
- [gpuConversion2-report.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpuConversion2-report.md)
- [gpuConversion3-report.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpuConversion3-report.md)
- [gpuConversion4-report.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpuConversion4-report.md)
- [gpuConversion10-report.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpuConversion10-report.md)
- [mission-render-separation-and-prediction.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/mission-render-separation-and-prediction.md)
- [smooth-scrolling-timing-plan.md](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/smooth-scrolling-timing-plan.md)
- [Previous integration plan before consolidation](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/gpu-integration-plan.md).

Source branches R1–R10 and presentation experiments remain unchanged; pinned links in the active plan point to their original work. Add new documentation only for distinct durable reference material or dated test evidence; update the active plan rather than creating another roadmap.
