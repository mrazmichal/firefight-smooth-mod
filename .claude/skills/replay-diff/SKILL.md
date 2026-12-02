---
name: replay-diff
description: Run the local deterministic replay screenshot diff (GPU vs CPU parity) and read the result. Use before claiming camera, replay or geometry changes are verified.
---

# Replay diff

Command and rules: AGENTS.md, section "CI" ("Local replay diff"). Run that command unchanged.

Reading the result:
- Pass/fail comes from the `gpu_title_parity` and `gpu_demo_level1_parity` CTest results, not from your judgment of the images.
- On failure, classify first (code regression, stale test, infrastructure; AGENTS.md rule 4). Look at the diff output in `--output-on-failure` and at the saved frames.
- Never change goldens or weaken assertions to get green. A deliberate visual change needs Michal's approval.
- No GL or xvfb available: the check is unavailable, record it as open, not PASS.
