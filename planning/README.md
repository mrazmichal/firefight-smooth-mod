# Integration planning workspace

Planning only. No production changes are authorized by these documents. Recipient GPU revision [0084221](https://github.com/mrazmichal/firefight-smooth-mod/tree/008422136feddc431ebc875fa78b66f5270eb1f9), donor CPU [6396392](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113), planning branch baseline e321825. Full recursive tree listings were retrieved without truncation; source files selectively inspected. The planning branch production tree matches GPU baseline. No build, gameplay or performance certification.

Read in order:
1. [System catalog](SYSTEMS.md) — stable IDs, features, source paths, maturity, dependencies and runtime stages.
2. [Architecture and diagrams](ARCHITECTURE.md) — component relationships, frame sequence, coordinate and lifecycle contracts, implementation DAG.
3. [Phase 1: selective CPU/GPU integration](PHASE-01-MERGE.md) — executable plan for the first implementation milestone, with file disposition and ordered slices.

The existing [merge roadmap](../docs/cpu-gpu-integration-merge-plan.md) remains historical context for this planning refinement; where its serial-CI language conflicts, the proposed execution rule here is implementation-first with asynchronous CI. Do not start implementation until this first phase is approved. Future feature plans are intentionally not elaborated yet.

## Scope
Preserve original 33 ms simulation, demo/network/RNG behavior, game content and legacy CPU fallback. Native indexed GPU is the principal rendering target; reuse donor semantics without importing a competing native CPU renderer. Features: independent FPS, smooth presentation, native resolution, expanded widescreen/zoom, HUD/aim/environment, local active prediction, GPU batching/cache, desktop/browser lifecycle. No release/default/deployment change implied. Native CPU is deferred, not deleted from donor.

## Working method
Use actual source and three-way diff from merge base df3491aa78289d7e94566373f70f447635e88ffe. Keep GPU-only improvements; port missing CPU semantics. A file's differing blob does not mean all its changes are useful. No bulk cherry-pick or wholesale CPU merge. Keep one coherent implementation slice in progress; CI may run concurrently with the next dependency-safe slice. Record implementation and validation independently. Use existing checks, no new test suites or speculative refactors. Only confirmed blockers interrupt work. Preserve at least one completing CI checkpoint per meaningful integration milestone; do not let perpetual cancellation erase evidence.

## External design references
- [C4 model](https://c4model.com/) — static component and dynamic views are distinct.
- [Branch by Abstraction](https://martinfowler.com/bliki/BranchByAbstraction.html) — incremental replacement behind an existing interface.
- [OpenAI ExecPlans](https://developers.openai.com/cookbook/articles/codex_exec_plans) — self-contained milestones, observable outcomes and recoverable context.
- [OpenAI long-horizon tasks](https://developers.openai.com/blog/run-long-horizon-tasks-with-codex) — milestone-based execution and checkpoints.
These inform planning methodology, not claims about the repository.
