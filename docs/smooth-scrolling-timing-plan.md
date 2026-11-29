# Smooth scrolling timing plan

This plan follows the browser and determinism goals in the [porting plan](porting-plan.md). The game runs a 33 ms simulation tick at its usual 30 Hz setting. Smooth mode can draw extra frames between ticks. Keep the simulation interval, input application, and network lockstep rules while improving frame pacing. Preserve the immediate local cursor and trigger feedback, and keep muzzle flashes tied to simulated shots.

## 1. Skip the idle wait when the engine can consume queued events

**Status.** Implemented in `1eafbcf`. Broader regression testing remains.

**Problem.** [`Smooth::frame_due()`](../source/game/smooth.cpp) pumps messages before [`Eem::read()`](../source/engine/1ee/1ee_main.cpp). The pump can enqueue a due tick in Eem after the previous read came back empty. The old idle check relied on that previous result. It could ask SDL to wait until the next timer deadline even though Eem already had work. SDL waits on its own event queue, so the pending Eem event does not wake it.

**Change and benefit.** Check the Eem queue before waiting. Keep the wait when the queue is empty or the engine is in `eem_NetWait`, where it cannot consume queued events. In one matched 60 Hz browser run of `level1`, the single-player prototype improved from 56.5 to 60.0 submitted frames per second and reduced submission gaps of at least 25 ms from 46 to zero over 15 seconds.

**Risk and verification.** Processing events sooner changes how ticks are grouped before rendering. The prototype was scoped to smooth single-player missions, so its result does not cover every caller of the committed guard. Replay the original and golden demos and check input and network synchronization. Include timed browser replays with `smooth=2` so they exercise the extra frames.

## 2. Pace web mission frames with requestAnimationFrame

**Status.** Prototyped in a separate worktree. High-refresh behavior still needs measurement.

**Problem.** The game's browser presentation path already waits for `requestAnimationFrame` (rAF). `Smooth::frame_due()` also estimates when to draw from an SDL display mode. The web SDL backend supplies no refresh rate, so the estimate uses 60 Hz. If exactly one physical refresh has elapsed since drawing started, the formula can request another 6 ms of delay at 120 Hz or 8 ms at 144 Hz. It can also reject a frame when a tick deadline is near.

**Change and benefit.** In an active, timed web single-player mission with `smooth=2`, process pending events and due simulation steps after rAF, then draw and let the presentation path pace the next iteration. Keep the queue fix from item 1. The combined prototype removed both idle and extra frame delays in the sampled intervals and replayed all 4,278 blocks of `level1` in sync. This fits the existing JSPI and Asyncify architecture.

**Risk and verification.** Higher refresh rates cost more CPU and GPU time, particularly at `scale=2`. A tick that becomes due just after the last check can wait until the next refresh. Compare against item 1 alone at 60, 120, and 144 Hz. Record submission gaps, simulation steps per second, time from input to local feedback and to simulation, and drawing cost at both scales. Check the WebGL and SDL presentation paths, and test focus loss and recovery before widening the scope.

## 3. Investigate level-object builders that run during drawing

**Status.** The dependency and differing tick batches are confirmed. A gameplay divergence from this cause has yet to be reproduced.

**Problem.** [`World::display()`](../source/game/world.cpp) can activate objects on layers 1–8 after a batch of simulation ticks. Smooth mode disables those builders on render-only frames, but the batch size still depends on timing. If a batch contains two ticks, the builders see the camera after the second tick. In the matched 60 Hz test above, the control drew 46 frames after two-tick batches and the queue-fix run drew none after multiple ticks. Layer 9 already has a separate builder pass in the simulation.

**Change and benefit.** Log the simulation tick, layer, level object number and builder order at [`Level::build()`](../source/engine/1sp/1sp_lev.cpp). Compare identical recorded input with regular rendering and with controlled batching. Include a mission that crosses the activation boundary for a door or switch. If the traces diverge, prototype a fixed simulation phase for the remaining builders. Preserve the original camera bounds, builder traversal order, pause and menu rules, and the relationship to checksum calculation.

**Risk and verification.** Moving a builder can change when an object becomes active or solid, when it receives messages, or the order of other state changes. This can affect original demos and network lockstep. Compare activation traces and per-tick checksums across frame rates, check original and golden demos, and verify browser-to-desktop multiplayer. One successful `level1` replay gives evidence for that replay only.

## 4. Investigate interpolation after stalls and pauses

**Status.** The interpolation formula can clamp to an endpoint after a late tick. Visible camera jitter from this cause has yet to be measured.

**Problem.** [`Smooth::tick_done()`](../source/game/smooth.cpp) estimates the tick time from the previous estimate and the clock after simulation. After a long stall or a batch of catch-up ticks, the computed progress `alpha` can jump to an endpoint. Submission timing alone cannot tell whether this produces visible uneven motion.

**Change and benefit.** Record the due and consumed times of individual ticks, `alpha`, and the displayed camera position through a controlled stall and a pause/resume cycle. If camera motion is uneven at steady frame intervals, associate the planned time of each consumed tick with its interpolation snapshot and interpolate on that timeline, one tick behind. Rebase the snapshot history at discontinuities such as dropped ticks and focus recovery.

**Risk and verification.** An incorrect timestamp for a catch-up tick can worsen jitter or increase visual latency. Keep this data on the rendering side and check camera and ship motion together. Verify object and camera jumps, pause/resume, long frames, and demo sync.

## 5. Fix the pending rAF wait before enabling ffRafLoop

**Status.** Reproduced with a controlled callback test. The page does not enable this optional branch.

**Problem.** In [`wait_for_frame()`](../source/compat/browser.cpp), the `ffRafLoop` branch checks whether the tab is hidden before requesting rAF. If the tab becomes hidden after the request, the wait has no timer fallback and can remain pending until the browser delivers rAF again.

**Change and benefit.** Before enabling the option, use one wait that can complete via rAF or a fallback timer. When either wins, settle the wait once and cancel the other pending action. This lets the game regain control when a tab is hidden during the wait.

**Risk and verification.** A callback left behind by a prior wait could complete a later one or accumulate across visibility changes. Test repeated hide/show transitions, a tab already hidden before the request, and repeated fallback completions. This fix has no frame-rate benefit for the current default path.
