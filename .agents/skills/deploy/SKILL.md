---
name: deploy
description: Commit, push and deploy the current Fire Fight working branch as quickly as possible, then provide build tracking and playable preview links. Use for deploy, publish, commit and push for a playable preview.
---

# Deploy Fire Fight

Repository: mrazmichal/firefight-smooth-mod.

## Priority: time to playable

Prioritize getting the requested changes to GitHub Pages quickly. Do not wait for optional local tests or for the deployment to finish before returning links. Preserve mandatory CI checks; never bypass them.

## Procedure

1. Determine the current working branch from the local checkout or the explicitly established branch in the conversation. With remote-only tools, verify its current remote HEAD. Do not assume the default branch. Ask only if the active branch cannot be determined.
2. Inspect status and diff (or the intended remote changes). Preserve unrelated changes, do not commit secrets, and do not stage unrelated work.
3. Commit intended changes with a concise descriptive English message, then push to that same branch. With remote-only tools, create the commit on the current HEAD and update its ref without force, using the expected HEAD where supported. If no changes exist, do not create an empty commit just to deploy.
4. Verify the remote branch HEAD. A normal push triggers the project's Branch Web Build workflow. Find its run for the exact commit SHA and branch. If a build is already queued/running, do not duplicate it. If no new build is needed, reuse the existing valid deployment; if rebuilding is explicitly requested, use an available supported workflow trigger or rerun and report any limitations.
5. The successful Branch Web Build persists a snapshot; Publish branch web previews then assembles snapshots and deploys to GitHub Pages. Build success alone is not deploy success. Inspect available status once; do not start continuous polling, scheduled tasks, webhooks or notification services.
6. Return links promptly, even if the build is queued or running. If the run is not yet discoverable, give the branch-filtered Actions page instead and label it as such. Include a direct run URL whenever available.
7. Run relevant optional tests when practical without delaying the push or links (for mobile controls: `node tests/mobile_controls_test.js`). CI can run in parallel. Report actual results, or pending/not run; do not invent success. Report known failures.

## Links

- Commit: `https://github.com/mrazmichal/firefight-smooth-mod/commit/<full-sha>`
- Build tracking: `https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/<actual-run-id>`
- Fallback tracking: `https://github.com/mrazmichal/firefight-smooth-mod/actions?query=branch%3A<branch>` (URL-encode query value).
- main: `https://mrazmichal.github.io/firefight-smooth-mod/`
- Other branches: `https://mrazmichal.github.io/firefight-smooth-mod/branches/<branch>/` (encode individual path segments, preserve slashes).
- For mobile testing append `?touch=touch&v=<short-sha>` where supported by that revision. If the current build generates `play-dual-stick.html`, it may be used for a fresh entry point. Do not assume it exists in older revisions. The version query is a cache-busting hint, not proof of deployed revision.

## Safety and output

Never switch branches, merge into main, reset, force-push or overwrite unrelated work as part of normal deployment. Do not deploy a different branch without explicit instruction.

Reply in the user's language. Keep it short: branch, commit link, brief summary, actual test/build/deploy status, **Sledovat deploy** and **Hrát** links. If publication has not been verified, explicitly say the play URL may still serve an older build. No live monitoring or notifications.
