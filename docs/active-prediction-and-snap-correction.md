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

### Shared visual correction model

At reconciliation, evaluate the old displayed trajectory and the new raw predicted trajectory at the same presentation timestamp. Initialize a visual offset e0 = old_display - new_prediction, including any residual previous offset. Render new_prediction + e(t). Record raw prediction error against the authoritative snapshot separately from visual correction size. Never feed the offset into simulation, collisions or activation. Use elapsed seconds rather than per-frame coefficients; handle angles by shortest wrapped difference. Reset on teleport, respawn, invalid history and major discontinuities.

| Mode | Algorithm | Pros | Cons |
|---|---|---|---|
| R0 Snap | e = 0 immediately | Exact baseline, no residual offset | Visible discontinuity |
| R1 Linear | e = e0 * max(0, 1 - t/T) | Finite duration, simple | Abrupt changes in correction velocity |
| R2 Exponential | e = e0 * exp(-t/tau) | Frame-rate independent, gentle convergence | Long tail, may retain error |
| R3 Critically damped spring | e'' + 2*w*e' + w*w*e = 0 | Can preserve correction velocity and smooth transitions | State, tuning; arbitrary initial velocity can still cross zero |
| R4 Adaptive | Choose decay or snap based on error magnitude and context | Balances precision and smoothness | Thresholds, possible mode switching artifacts |
| R5 Rewind and replay | Restore corrected historical state and replay buffered inputs | Reconstructs current predicted state after delayed correction | Not itself a visual smoothing method; mostly relevant to networking |

Start with R0. For later R1/R2 experiments, try durations or time constants around one tick, then vary them using measurements, not as predetermined defaults. For R3 use a stable analytical or time-step-independent solution. R4 can use screen-pixel error, collision context, hysteresis and a hard maximum residual; avoid smoothing through walls. For camera and ship, preserve a coherent transform and measure whole-screen correction as well as relative object motion. Never smooth genuine teleports.

Expose correction strategy independently of A/B/C presentation strategy. Compare raw forecast error, displayed jump, correction duration, residual offset, frame times, input latency and camera jitter with identical recorded inputs. Keep snap available even if another mode becomes the default.

### Minecraft reference and limits

Mojang's [Bedrock player movement overview](https://mojang.github.io/bedrock-protocol-docs/guides/player-movement-overview/) documents authoritative correction of historical ticks followed by client input replay. The [correction packet documentation](https://mojang.github.io/bedrock-protocol-docs/1.26.65/packets/correct-player-move-prediction-packet/) distinguishes prediction correction from direct movement updates. This does not establish a particular visual offset decay algorithm. Java Edition also supports forced player position corrections and interpolation of remote entities (see [Java protocol reference](https://minecraft.wiki/w/Java_Edition_protocol/Packets) and [movement and collision analysis](https://minecraftdocs.dev/systems/entities/movement-and-collision)). Do not equate network reconciliation with Fire Fight's local one-tick visual prediction. Rewind/replay is an optional future direction, not required for the initial local implementation.

## Minecraft comparison

Minecraft's normal simulation runs at 20 Hz (50 ms). Java Edition uses partial-tick rendering/interpolation and local player movement; Bedrock's network protocol includes client movement prediction and authoritative corrections with input replay. These are architectural inspirations, not evidence that Minecraft uses the exact proposed per-render-frame Fire Fight algorithm. Network reconciliation across multiple ticks is a different problem from a local one-tick visual forecast. No particular Minecraft version's correction implementation has been independently audited for this document.

## Minecraft-inspired hybrid: interpolated position, responsive orientation

Minecraft Java's partial-tick approach illustrates a useful alternative to predicting translation: interpolate confirmed positions between the previous and current ticks while handling selected visual input (notably mouse look) at render cadence. This is distinct from network movement prediction and reconciliation. Exact behavior varies by version and entity; see the [Fabric rendering concepts documentation](https://docs.fabricmc.net/develop/rendering/basic-concepts) for render tick progress. This analogy is not a claim that every Minecraft subsystem uses the same timing.

For Fire Fight, add an optional comparison mode D (proposed name: `interpolate-responsive-heading`):

| Component | Mode D |
|---|---|
| Ship position | A: interpolate confirmed positions |
| Camera translation | A: interpolate coherently with ship position |
| Ship orientation | Read-only, input-aware visual prediction; respect original turn rate and angle wrapping |
| Other objects | A by default |
| Firing, collisions, damage, AI | Authoritative simulation only |

Advantages: potentially faster perceived steering response without speculative camera translation, wall penetration or translation snap artifacts. Drawbacks: translation still has approximately one tick (33 ms) of presentation delay; predicted heading may disagree with travel direction, sprite orientation or actual firing direction. Discrete sprite angles may limit visible improvements. Do not directly map mouse position to heading if the original controls impose turn-rate constraints. Use snap for initial heading correction, then evaluate alternative angular correction modes if necessary.

Compare D with A/B/C under identical recorded inputs, especially sharp turns, stationary rotation, braking and firing while turning. Measure heading error, input-to-visible response, camera jitter and perceived mismatch between heading and motion. Keep D optional; do not replace the agreed C + snap baseline or change the authoritative input protocol.

## Implementation and validation plan

- [ ] Establish a deterministic reference on main; verify the merged scheduler and builder ordering.
- [ ] Add B and preserve A as selectable reference modes.
- [ ] Inspect original player motion and input paths; isolate reusable pure motion calculation.
- [ ] Implement C for local ship and camera with snap correction only.
- [ ] Add telemetry: prediction errors in world units and screen pixels (mean, p95, max), correction frequency, frame times, input-to-visible latency, tick backlog.
- [ ] Compare A/B/C at 60/120/144/240 Hz, constant speed, turns, acceleration, braking, walls, boundaries, stalls, pause/resume and respawn.
- [ ] Verify original and golden demos, per-tick checksums and broader state, same input-to-tick assignment, render-disabled versus rendered paths, JSPI/Asyncify and desktop. Keep multiplayer on validated legacy behavior initially.
- [ ] Evaluate optional mode D (interpolated translation + responsive visual heading) independently of C.
- [ ] Evaluate whether snap artifacts justify adding adaptive correction; select default mode based on measurements.

No gameplay code is changed by this document. All performance and quality expectations are hypotheses until tested.
