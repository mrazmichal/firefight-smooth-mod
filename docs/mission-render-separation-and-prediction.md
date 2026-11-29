# Fire Fight: Simulation and Rendering Separation

**Architecture proposal and experimental roadmap — November 29, 2026**

Working branch: `experimental/mission-render-separation`. This document builds on [smooth-scrolling-timing-plan.md](smooth-scrolling-timing-plan.md), but establishes simulation/presentation separation as the primary architectural goal. It describes a proposal, not a completed implementation.

## 1. Goals and invariants

**Modernize the visuals and responsiveness, not the original game.** The original Fire Fight should remain the authoritative simulation core. The presentation layer observes its state and can interpolate or predict visuals independently of the simulation frequency.

- Preserve the original 33 ms interval (approximately 30.3 Hz), physics, AI, collisions, gameplay rules, RNG, and input protocol.
- Preserve the ordering of gameplay operations, demo compatibility, checksums, and multiplayer lockstep.
- Neither the number of rendered frames nor the selected presentation strategy may determine the simulation outcome when the same inputs are assigned to the same ticks.
- Achieve consistent rendering at 60/120/144/240 Hz and minimize visual latency.
- Minimize changes to the historical engine; do not rewrite physics or every blocking loop merely for rendering.
- Preserve both JSPI and Asyncify. Do not require a second thread; logical independence is the first goal.

## 2. Target architecture

```mermaid
flowchart TD
    I["Input / demo / multiplayer"] --> S["Authoritative simulation — 33 ms"]
    S --> B["Fixed object activation phase"]
    B --> P["Visual state interface / snapshots"]
    P --> A["A — interpolation"]
    P --> E["B — extrapolation"]
    P --> C["C — active prediction"]
    L["Live local input — read-only"] --> C
    A --> R["Shared renderer"]
    E --> R
    C --> R
    F["Presentation clock / rAF"] --> R
```

The diagram represents the intended responsibilities, not an approved historical execution order. The exact boundary between snapshot capture, builder activation, `View::run()`, and checksums must be derived from the reference engine and validated.

The original tick/event machinery controls simulation time. The display refresh cadence controls presentation time (requestAnimationFrame on the web). Rendering must not write to authoritative state or consume inputs intended for the simulation. A single thread is sufficient if scheduling allows ticks to be processed on time and frames to be rendered between them; however, this does not provide isolation from blocking or overload.

The interface does not need to copy the entire world. Visual data is sufficient: stable object identity, tick and timestamp, position, camera, and, where appropriate, rotation, velocity, and discontinuity information. Snapshots must be consistent. Visual calculations must not affect the bounds used for object activation or collisions. Conversely, rendering must account for culling and the availability of static layers at predicted viewport edges.

## 3. Verified starting point

### Experimental commit

[c19a788](https://github.com/mrazmichal/firefight-smooth-mod/commit/c19a788f0fbd6fd09023e7adef31bafadb599586) changes six files:

| File | Change |
|---|---|
| game.cpp | Moves rendering decisions into the mission scheduler; experimental post-tick activation |
| kbdsta.cpp / kbdsta.h | Adds `poll_step()` and `between_steps()`; preserves original Eem handling |
| smooth.h | Updates a scheduling comment |
| world.cpp / world.h | Adds `activate_display_layers()` for layers 1–8 (depending on detail level) |

The experimental builder phase is limited to timed web single-player with `smooth=2`, excluding untimed, headless, and network modes. It preserves the original bounds, layer order, and pause/menu gate, but changes activation frequency (every tick instead of every rendered batch) and its ordering relative to `View::run()`. `Smooth::tick_done()` runs before the builders. This is a significant regression risk, not proven equivalence. Other paths remain legacy paths. Successful compilation and replay tests were not verified when preparing this document.

### Existing Smooth infrastructure

[smooth.cpp](../source/game/smooth.cpp) already contains:

- Two positional snapshots, `Step steps[2]`, indexed by tick parity, with 16.16 object positions, camera positions, and the followed ship's position.
- `tick_done()` captures state; `begin_frame()` calculates alpha and coordinates the camera and ship.
- `blended()`, `object_shift()`, `view_object()`, `plane_origin()`, and a shared subpixel positioning model for objects and the level.
- Large-jump detection, exceptions for screen-space objects, and protection against shimmering for stationary objects.
- `frame_due()` still uses an estimated refresh rate, waiting, and a near-tick cutoff. The scheduling paths are not yet fully independent.
- Object identification by address and RTTI reduces, but does not eliminate, the risk of address reuse by another object of the same type; validate object lifetimes before introducing prediction.

Most of this infrastructure already exists in main; it is not new to the experimental commit. The snapshots do not constitute a fully independent rendering world: the renderer still reads live objects. Extrapolation, input-aware prediction, and prediction corrections have not yet been implemented.

## 4. Three modes built on the same interface

Implement all three modes in one working branch, sharing snapshots, time calculations, renderer, culling, and subpixel transformations. Keep mode A as a reference instead of removing it when introducing prediction. Configuration names are proposals only (e.g. `presentation=interpolate|extrapolate|predict`); preserve compatibility with the existing `smooth` setting.

| Mode | Principle | Latency / risk |
|---|---|---|
| A — Interpolation | Between N-1 and N | Approximately one additional tick of latency; faithful motion |
| B — Linear extrapolation | From N using the last change in position | No additional interpolation tick; errors when motion changes |
| C — Active prediction | From N, including live local input and corrections | Visual response before the next tick; greater complexity |

For regular ticks with T=33 ms and alpha=clamp((presentationTime-tickTime)/T,0,1):

```cpp
// A: existing principle
visual = prev + (cur - prev) * alpha;
// B: first simple experiment
visual = cur + (cur - prev) * alpha;
```

Mode C additionally requires a motion model for the player's ship and access to current input without interfering with the Eem/KbdStat protocol. Responsiveness means the next available visual frame, not zero physical latency or earlier confirmation of gameplay events. Mode B alone does not react to new input before a tick. A simple change to blended() is suitable as a mode B prototype, not a finished solution.

### Prediction rules

- Limit the prediction horizon to one tick; do not extrapolate indefinitely during stalls. Reset history after pauses, hidden tabs, teleports, respawns, or changes to the followed object.
- Handle the player's ship and camera together so that the ship does not drift relative to the image. Respect original camera behavior and map boundaries.
- Enemies and projectiles may be extrapolated; keep stationary objects stable. Add rotation later, handling angle wrap-around correctly. Preserve UI, radar, and screen-space objects.
- Collisions, damage, health, spawning/despawning, and object destruction are confirmed by the simulation. Immediate cosmetic firing effects may be considered later, with deduplication and handling of rejected predictions.
- When an authoritative tick arrives, calculate the difference between the prediction and confirmed state at the same point in time; smoothly resolve small errors in presentation time and reset large errors or discontinuities. Never store a corrected visual position as simulation input.
- Measure error in world units and screen pixels at different scales. For a sudden stop, a simple error estimate is speed × prediction horizon (e.g. 150 px/s × 33 ms = 4.95 px; illustrative, not a measured game speed).

## 5. Existing branches: what to reuse and what not to rewrite

GitHub state as of November 29, 2026, before this document was added. Ahead/behind counts are relative to main `af3ef287`.

| Branch | Ahead / behind | Recommendation |
|---|---:|---|
| main | 0 / 0 | Stable reference baseline; leave unchanged during the experiment |
| experimental/mission-render-separation | 1 / 0 | Working architectural foundation |
| feature/web-raf-mission-pacing | 1 / 0 | Integrate after independent validation |
| codex/skip-queued-event-wait | 1 / 4 | Separate queue-fix reference; do not duplicate when adopting rAF |
| smooth-scrolling-timing | 1 / 4 | Reuse documentation; do not merge blindly |
| subpixel-rendering | 0 / 4 | Historical reference; changes already in main |
| widescreen-support | 3 / 26 | Historical reference, unique setup action changes; do not merge the entire branch for prediction |
| claude/project-thread-5nefrq | 0 / 26 | Historical reference |
| claude/project-thread-l9hnij | 0 / 17 | Historical reference |
| claude/project-thread-on6oai | 0 / 14 | Historical reference |

### rAF and Queue fix: one integration, two savings

[Commit b08a543](https://github.com/mrazmichal/firefight-smooth-mod/commit/b08a5431d62f06dc4ff611c52fc48e0b0319346f) in `feature/web-raf-mission-pacing` changes only `source/engine/1ee/1ee_main.cpp` and `source/game/smooth.cpp`:

1. It includes the same functional queue guard as [1eafbcf](https://github.com/mrazmichal/firefight-smooth-mod/commit/1eafbcfcfb165d1fb80b833ef0ff8be5eb7405ec): do not wait when the Eem queue can be consumed; retain waiting during NetWait.
2. After pumping messages and checking the Eem queue, it allows active web single-player missions to render without a second estimated refresh clock or near-tick cutoff. According to the commit description, both SDL and WebGL presentation paths already wait for rAF. Legacy pacing remains in other modes.

There is no reason to implement these changes again or cherry-pick both commits. Adopt b08a543 as one logical step after checking compatibility with the scheduler, and validate both rendering backends. Subsequent changes to smooth.cpp may cause a conflict; resolve it according to the separation of responsibilities. The supplied plan documents a single 15-second level1 queue-fix test at 60 Hz: 56.5 → 60 FPS, gaps >=25 ms: 46 → 0. This is not comprehensive validation of rAF or prediction.

Preserve subpixel rendering, widescreen support, scaling, and the existing WebGL path from the current baseline. Do not delete historical branches and their builds; they may be needed for the comparison website. Do not integrate older branches without a specific reason.

## 6. Recommended implementation roadmap

- [ ] Capture a reference run on main, recording checksums, builder ordering, object activation, and input-to-tick assignment.
- [ ] Verify compilation and regression behavior of c19a788. Remove remaining rendering side effects; in particular, validate builder ordering relative to View::run(), checksums, and snapshots. Do not claim determinism is resolved before testing.
- [ ] Define a unified read-only presentation interface using the existing Smooth infrastructure. Enable the same simulation without rendering; identify paths that depend on the rendered image.
- [ ] Keep A and add B as a simple option (initial changes ideally confined to Smooth). Add safe history resets and telemetry.
- [ ] Add smooth corrections and C for the player's ship and camera. Read live input separately without modifying the authoritative protocol.
- [ ] Integrate the rAF commit containing the queue fix independently; avoid introducing multiple changes at once. If existing pacing obstructs measurements, test its integration earlier in a separate commit.
- [ ] Add the experimental build to the comparison website, allowing A/B/C switching ideally during missions, with an appropriate visual-history reset.
- [ ] Complete regression testing, including multiplayer, desktop, JSPI, and Asyncify, before merging into main.

For further development, an optional `experimental/visual-prediction` branch can be created from the validated separation commit to isolate the benefits of prediction. There is no need to create a separate branch for each mode. This document intentionally lives in the existing separation branch; adding it does not create another branch.

## 7. Validation and acceptance criteria

### Simulation correctness (mandatory gate)

Identical inputs assigned to identical ticks must produce the same authoritative outcome in A/B/C, with rendering disabled, at 30/60/120/144/240 FPS, and with irregular frame intervals. Testing only the legacy headless/untimed path is insufficient because it bypasses the experimental builders. We also need timed replays in the active experimental mode and a way to suppress presentation while retaining the same simulation path.

- Eight original demos and four golden demos; compare per-tick checksums and broader state because Game::make_csum() is not a complete world-state hash.
- Trace object activation, doors, switches, collisions, RNG, and input ticks; compare ordering against the reference.
- Multiplayer without desynchronization; web/desktop and JSPI/Asyncify; pause, menu, focus recovery, respawn, teleport, long stalls, and multiple ticks in a batch.
- No prediction writes to simulation. Do not activate objects using the predicted camera. Verify that the image does not exhibit unwanted artifacts at viewport edges.

### Visual quality and performance

| Metric | What to measure |
|---|---|
| Frame times, 1% low, missed frames | Consistency at 60/120/144/240 Hz |
| Tick count, tick timing, backlog | Preservation of the 33 ms simulation |
| Input-to-visible-response | Whether C actually responds earlier than A/B |
| Prediction error | Mean, percentiles, maximum, and number of corrections in pixels and world units |
| Camera and relative ship position | Jitter during direction changes, stops, and corrections |
| CPU/GPU and draw/present time | Practical feasibility of high refresh rates |

Test scenarios: constant motion, acceleration, braking, rapid direction changes, rotation, collisions with obstacles, projectiles, spawning/despawning, and movement at map boundaries. Compare A/B/C in the same build and scenarios. Establish acceptable visual-error thresholds based on measurements and playtesting rather than assuming that players will not notice discrepancies.

## 8. Overall recommendation

The priority is not to teach the historical game loop to render at 240 FPS. The priority is to make it indifferent to how many frames are rendered. First establish a safe boundary between authoritative simulation and presentation, reuse the existing Smooth snapshots and subpixel model, and then compare interpolation, extrapolation, and active prediction using a single renderer.

Prediction is particularly promising for responsive action-game control of the player's ship and camera. Prefer it as a research direction, not as a predetermined winner without measurements. Keep mode A as a fallback and reference. rAF pacing and the queue fix already coexist in another branch and will save duplicate implementation work; integrate them in a controlled manner. Consider a complete mission-loop rewrite or multithreading only if smaller changes cannot deliver the required smoothness.

**The result should be the original Fire Fight, with the same gameplay and determinism, but modern smoothness and responsive visuals.**

## References

- [Experimental branch](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/mission-render-separation)
- [Pacing branch](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/web-raf-mission-pacing)
- [Original timing plan](https://github.com/mrazmichal/firefight-smooth-mod/blob/main/docs/smooth-scrolling-timing-plan.md)
- [Comparison website](https://mrazmichal.github.io/firefight-smooth-mod/compare/)
- [Branch list](https://github.com/mrazmichal/firefight-smooth-mod/branches)

Basis: the supplied modernization plan, architectural discussion, and inspection of specific GitHub commits and smooth.cpp. This document introduces no source-code changes and does not establish successful compilation or runtime test results.
