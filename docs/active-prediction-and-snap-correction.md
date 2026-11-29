# Active visual prediction and snap correction

Design proposal — 2026-11-29

## Goal and baseline

Preserve the original Fire Fight simulation at 33 ms per tick (~30.3 Hz), including physics, collision ordering, RNG, demos and multiplayer protocol. Render independently at display cadence. The current main branch uses positional interpolation in `source/game/smooth.cpp`; the mission/render separation work is merged, but complete simulation independence still needs validation. See [the architecture roadmap](mission-render-separation-and-prediction.md).

## Presentation strategies

| Strategy | Calculation | Advantages | Drawbacks |
|---|---|---|---|
| A: interpolation | prev + (cur - prev) * alpha | Faithful, smooth motion | One tick of additional visual delay |
| B: extrapolation | cur + (cur - prev) * alpha | Simple, low latency | Overshoot at stops, collisions and turns; no early response to new input |
| C: active prediction | Advance a visual copy using current input and motion model | Earlier local visual response, potentially better accuracy | Model errors, corrections, complexity |

Alpha is elapsed presentation time since the last authoritative tick divided by the tick interval, clamped to [0,1]. Never predict beyond one tick. Keep all three strategies selectable for comparison; A remains the reference.

## Active prediction levels

| Level | Scope | Complexity |
|---|---|---|
| P0 | Constant velocity extrapolation | Low |
| P1 | Estimated acceleration | Low-medium |
| P2 | Current local input, read-only | Medium |
| P3 | Shared original motion physics, inertia, rotation | Medium-high |
| P4 | Read-only static collision queries and map boundaries | High |
| P5 | Speculative whole-world simulation, AI and dynamic interactions | Very high; not initially recommended |

Prefer P3 for the player and camera, eventually P4 if needed. Reuse pure motion calculations rather than inventing a second physics model. Inspect existing ship movement before extracting anything; do not execute legacy gameplay methods on live objects for prediction. Enemies and projectiles can initially use B, unpredictable objects A, stationary objects no prediction. Mixed timelines may create relative motion artifacts and need testing.

## Visual artifacts

| Artifact | Cause | Initial mitigation / later option |
|---|---|---|
| Rubberbanding | Predicted position differs from next confirmed state | Snap immediately; later evaluate smoothing |
| Overshoot | Incorrect braking or turning estimate | Shared motion model; one-tick horizon |
| Jitter | Repeated corrections at tick boundaries | Measure correction frequency; later adaptive smoothing |
| Wall clipping | Predicted motion ignores a collision | Static collision queries or limit prediction near walls |
| Camera jitter | Position correction moves the whole viewport | Compute ship and camera coherently from one state |
| Relative sliding | Objects rendered on different timelines | Compare mixed modes; align camera and object transforms |
| Rotation snapping | Angle wrap or discrete sprite angles | Shortest-angle math; respect sprite quantization |
| Ghost projectiles / false hits | Speculative gameplay events are not confirmed | No speculative firing, damage, spawning or destruction initially |
| Edge pop-in | Predicted viewport exceeds available render data | Conservative rendering margin; never activate gameplay objects from predicted camera |
| Stale history | Teleport, respawn, pause, hidden tab, stall or object reuse | Invalidate snapshots and reset prediction |

## First implementation: snap correction

Choose immediate correction deliberately, as a baseline that exposes prediction error without hiding it behind smoothing.

1. Capture a consistent authoritative visual snapshot at each completed tick, with identity and timestamp.
2. Read current local input without consuming or modifying the original Eem/KbdStat input protocol.
3. Compute a temporary visual state from the last snapshot and current input using a read-only/pure motion model. Never accumulate predicted state into authoritative state or advance RNG.
4. Limit the prediction horizon to 33 ms. Derive camera and ship from the same predicted state.
5. When a new authoritative snapshot arrives, compare the predicted and confirmed positions at the **same timestamp**. Record error before discarding the prediction.
6. Immediately rebase on the new confirmed state, without retaining a correction offset. Predict again from this base for the current presentation time. There is no requirement to display an extra frame of the unpredicted state.
7. On discontinuities or invalid history, reset immediately and render confirmed state. Never extrapolate indefinitely during stalls.

Illustrative pseudocode (not a finished engine implementation):

```cpp
on_tick(snapshot) {
    record_error(prediction_at(snapshot.time), snapshot);
    base = snapshot;
    reset_visual_prediction();
}

on_render(now, live_input) {
    dt = clamp(now - base.time, 0, tick_duration);
    visual = predict_read_only(base, live_input, dt);
    render(visual);
}
```

Record the actual prediction previously presented, or reconstruct it using the same historical inputs, rather than retroactively substituting new input. The prediction function must respect the original fixed-step motion rules; fractional visual evaluation is not permission to change simulation timestep.

## Later correction alternatives (not in initial implementation)

| Method | Benefit | Trade-off |
|---|---|---|
| Snap | Immediate correction, simple baseline | Visible jumps |
| Linear offset decay | Simple gradual correction | Rubber-like motion |
| Exponential decay | Smooth convergence | Residual visual error |
| Critically damped spring | Smooth convergence with suitable tuning | Additional state and tuning |
| Adaptive correction | Small errors smoothed, big errors snapped | More thresholds |
| Rewind and replay | Rebuilds prediction after authoritative correction | Does not alone hide visual jumps; unnecessary full rollback for local single-player baseline |

## Minecraft comparison

Minecraft's normal simulation runs at 20 Hz (50 ms). Java Edition uses partial-tick rendering/interpolation and local player movement; Bedrock's network protocol includes client movement prediction and authoritative corrections with input replay. These are architectural inspirations, not evidence that Minecraft uses the exact proposed per-render-frame Fire Fight algorithm. Network reconciliation across multiple ticks is a different problem from a local one-tick visual forecast. No particular Minecraft version's correction implementation has been independently audited for this document.

## Implementation and validation plan

- [ ] Establish a deterministic reference on main; verify the merged scheduler and builder ordering.
- [ ] Add B and preserve A as selectable reference modes.
- [ ] Inspect original player motion and input paths; isolate reusable pure motion calculation.
- [ ] Implement C for local ship and camera with snap correction only.
- [ ] Add telemetry: prediction errors in world units and screen pixels (mean, p95, max), correction frequency, frame times, input-to-visible latency, tick backlog.
- [ ] Compare A/B/C at 60/120/144/240 Hz, constant speed, turns, acceleration, braking, walls, boundaries, stalls, pause/resume and respawn.
- [ ] Verify original and golden demos, per-tick checksums and broader state, same input-to-tick assignment, render-disabled versus rendered paths, JSPI/Asyncify and desktop. Keep multiplayer on validated legacy behavior initially.
- [ ] Evaluate whether snap artifacts justify adding adaptive correction; select default mode based on measurements.

No gameplay code is changed by this document. All performance and quality expectations are hypotheses until tested.
