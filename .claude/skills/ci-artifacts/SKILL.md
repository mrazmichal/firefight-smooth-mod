---
name: ci-artifacts
description: Pick CI commit tags, find and download CI runs and artifacts (Windows, web), and triage a failed run. Use when requesting CI or reading CI results.
---

# CI and artifacts

Tags, artifact names and the `gh` commands: AGENTS.md, section "CI". Don't copy them here.

Steps:
1. Before requesting CI, `gh run list -b cpuGpuIntegrationMerge -w CI -L 5` and reuse valid evidence for the same SHA. Don't poll, sleep or dispatch duplicates.
2. Choose the narrowest tag (`[ci]` by default; `[full-ci]` once, before the merge).
3. Download artifacts with `gh run download <run-id> -n <artifact> -D <dir>` (14 days).
4. Failed run: read only the failing job's log, then classify: code regression, stale test, or infrastructure. Infrastructure: stop after two focused attempts and record it. Never disable tests or change goldens.
5. Record run URL, tested SHA and result in the ledger row. Queued, cancelled or skipped is not a pass.

## Playable web preview (publish step)

- `Branch Web Build` only stores a snapshot of the branch. The page changes only after `Publish branch web previews` (workflow on `main`) runs; its automatic trigger after the build has been missed more than once, so Pages kept an old build.
- After the build succeeds: `gh workflow run "Publish branch web previews" --ref main` (once; needs Michal's approval in auto mode), wait for `assemble` and `deploy` to succeed.
- Check the version on the page: "Build <commit>, <time>" under the buttons (also in the console). It must match the commit you built; hard refresh (Ctrl+F5) if it does not.
- Play with `?renderer=gpu&smooth=2`; without parameters the page runs Legacy CPU.
- URL: https://mrazmichal.github.io/firefight-smooth-mod/branches/<branch>/
