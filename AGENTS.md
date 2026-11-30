# AGENTS.md

## Start here (ChatGPT, Codex and other agents)

1. Read [implementation_plan.md](implementation_plan.md), the single live task/status ledger; [merge_plan.md](merge_plan.md), the donor extraction strategy; [the CPU + GPU architecture plan](docs/cpu-gpu-integration-merge-plan.md); and [CLAUDE.md](CLAUDE.md), the technical reference. Historical plans do not define current task order.
2. At every new session fetch current HEAD and checklist; inspect current source and any relevant local instructions. Never rely on stale conversation state.
3. Work only on cpuGpuIntegrationMerge, with pinned donor 6396392 and common ancestor df3491a. No changes to main, donor, defaults, deployment or goldens without explicit authorization. No wholesale merge or mass cherry-pick.

## Agent roles

- Default: [Implementation Agent](IMPLEMENTATION_AGENT.md). Use this role unless the user selects acceptance.
- When explicitly asked for acceptance, read [ACCEPTANCE_AGENT.md](ACCEPTANCE_AGENT.md) and prioritize verification and repair of existing functionality.
- Role-specific priorities supersede implementation-first wording in historical instructions; shared invariants, evidence requirements and milestone gates apply to both. Both roles may repair production code and tests in their scope.

## Shared engineering rules

- Never passively wait or poll CI in a sleep/retry loop. Do not manually dispatch duplicate runs. Use automatic focused fixtures on relevant pushes; request CI, GPU parity, browser restart or zoom acceptance at coherent feature boundaries when relevant, not per commit. Do not cancel running or queued CI because of newer commits. Documentation-only updates do not need a build. Respect current workflow triggers; do not modify workflows merely to suppress failures.
- A failing test is evidence to investigate, not proof of a production bug. Check its assertion, expected behavior, fixture, configuration, revision and environment against the actual game contract. Classify confirmed code regression, incorrect/stale test, infrastructure failure, or unresolved. Fix confirmed relevant code regressions first. Fix demonstrably incorrect tests only with a documented independent rationale and preserve intended coverage; never weaken assertions, change goldens or disable tests just to obtain green CI. Record unrelated or suspect failures and continue independent work if safe; do not call unresolved required checks PASS.
- Stop dependent work only for a real missing prerequisite, confirmed relevant failure, or unresolved high-risk behavior that the next step relies on. If no safe work remains, record blocker and return control; do not wait. Milestones remain unaccepted until their required evidence exists; do not activate unverified gated features solely to advance the checklist.
- Keep the original v1.1 simulation, 33 ms ticks, RNG, collision, activation, input protocol, demos and multiplayer. Rendering/prediction/zoom are presentation-only. Keep CPU default and Node/headless CPU. Strict GPU must not silently fall back or upload stale CPU pixels.
- Use canonical ff_render and existing Smooth. Preserve indexed palette order, clipping, aliases, asset revisions and context generations. No routine GPU gameplay whole-frame transfers. Prefer coherent vertical slices and ordinary usable opt-in over replay-only overrides.

## Concurrent work (both agents)

- Use separate local worktrees/checkouts if available, with isolated build outputs and preferences. The only integration/push target is cpuGpuIntegrationMerge; local temporary branches are allowed solely for isolation. Never force-push, reset another agent's work, or overwrite remote changes.
- The implementation agent owns the single IN_PROGRESS slot for new implementation. The acceptance agent works on IMPLEMENTED/VERIFYING items without taking that slot; record a short `Acceptance active: <IDs>; <paths>; <base SHA>` claim in the existing Evidence fields before overlapping-risk edits. Implementation agent records its active slice and relevant paths in its IN_PROGRESS evidence. Claims are coordination hints, not proof or a new status. Remove your claim when handing off or finishing; if ownership is unclear, choose independent work and report the collision.
- At each cycle start and immediately before editing/committing/pushing, refresh remote HEAD, current checklist, role instructions and active claims. Do not edit the other agent's active IDs or overlapping source/test paths without coordination. If a necessary repair overlaps, record the dependency and work on another group; no passive waiting.
- Commit small coherent changes. Before publishing, integrate latest remote changes, inspect overlapping diffs, and revalidate affected evidence. Use normal fast-forward pushes or a non-forced ref update with expected HEAD; if rejected, refresh and reapply only your changes. Never publish a stale whole-file checklist. Merge by stable ID, preserve other agent's evidence and recompute totals/milestones/next actionable ID from the merged ledger. If a semantic conflict cannot be safely resolved, report it and leave the remote intact.
- Before requesting CI, inspect queued/running and recent completed runs for relevant SHA, scope and inputs. Reuse valid evidence and avoid duplicate dispatches across roles. Do not cancel the other agent's CI. Keep tested SHA distinct from current HEAD.
- An acceptance repair can invalidate earlier evidence; reopen only affected criteria with rationale. A new commit alone does not invalidate unrelated evidence. G01 must be genuinely satisfied on integrated code before G work starts.

## Web previews and CI cadence

- On cpuGpuIntegrationMerge, relevant source/asset pushes may admit a playable web build at most once per 20 minutes; an explicit user-requested manual dispatch bypasses the interval. Do not manually dispatch previews merely to bypass throttling. A new admitted web build supersedes an unfinished older web compile; skipped pushes do not cancel builds.
- Publish successful playable snapshots even when HEAD has advanced, without replacing an already published newer revision with an older one. Retain the last working preview on failure. Build metadata includes revision and build time.
- CI, GPU parity, browser restart and zoom acceptance are independent from preview builds. Request only necessary focused checks on a coherent feature-boundary commit: `[ci]` selects Linux GCC + Mesa software GL; `[ci-windows]`, `[ci-macos]`, `[ci-web]` select their respective platforms only when a specific risk warrants them; `[gpu-parity]`, `[gpu-browser]`, `[gpu-zoom]` remain independent. Manual CI dispatch defaults to Linux and supports explicit platform or full scope. Reserve `[full-ci]` (all platforms and GPU checks) for final H consolidation after implementation, not intermediate milestones. Reuse newer evidence only where it covers the relevant changes; do not rerun historical commits routinely. Branch-only GPU workflows use push markers because GitHub manual dispatch requires the workflow on the default branch. Continue independent work while checks run; avoid duplicates.

## Persistent handoff

- For new implementation mark current ID IN_PROGRESS when starting; acceptance uses existing IMPLEMENTED/VERIFYING states and coordination claims; after implementation record commit/revision, checks actually run and outstanding evidence in implementation_plan.md. Use IMPLEMENTED for code awaiting checks, VERIFYING for submitted checks, DONE only for satisfied acceptance, BLOCKED for real dependencies and DEFERRED for explicitly approved scope deferral.
- Track test/run URL or ID, tested SHA and result when available. Queued/cancelled/skipped are not passes; a newer run may replace an older one only if it covers the relevant changes. Do not attribute tests on one SHA to unrelated later code.
- Update counts, next actionable ID and any blockers in the same ledger. Keep architecture/strategy documents as references; no competing task queues or per-commit diaries.
- End each work cycle with concise actual changes, verification results/pending items, and the next step. Do not claim execution if only source inspection or remote edits were possible.

## Documentation and implementation plan maintenance

- Keep active plans concise, current and actionable. They are current-state checklists, not development journals; Git, test code and CI retain historical details.
- Update or consolidate existing entries instead of appending chronological notes. Follow the evidence length and format rules in implementation_plan.md; use its Evidence / blocker column by default.
- Record verified outcomes, tested revisions, traceable evidence and unresolved blockers, not routine implementation activity. Keep limitations and acceptance criteria intact; never turn pending or partial checks into DONE.
- Use subordinate Markdown headings for exceptional evidence sections within the relevant phase. Preserve unique inventories, reproduction data and architectural decisions; avoid duplicate detail across documents.
- Remove superseded evidence and resolved blockers unless they have lasting significance. Do not create additional progress diaries or evidence files unless explicitly requested or needed to preserve otherwise unavailable information.
- Before committing, check heading hierarchy, stable checklist IDs, counts, milestones and acceptance criteria; make sure the next agent can identify actionable work without reading historical logs.
