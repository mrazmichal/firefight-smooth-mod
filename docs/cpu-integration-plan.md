# CPU integration — active implementation plan

Target: cpuIntegration. Baseline e9e3ba3, forked from df3491a. GPU plan is deferred reference, not current task order. Preserve main and source branches. Update this single checklist with commit/test evidence.

## Goal and rules

The existing renderer already runs independently at display cadence, including high-refresh displays; 33 ms is the authoritative simulation tick, NOT a rendering FPS cap. The simulation/render split is implemented and is the baseline, not a new feature to reimplement. Verify its invariants incrementally. The primary new goal is spatial precision: remove source-art-pixel stepping of camera, independently moving sprites and every parallax layer by retaining fractional visual coordinates to the output sampling stage. Existing smooth timing and refresh support must not regress. At output resolutions where physical pixel-center sampling alone cannot show a fractional displacement, evaluate optional coverage/RGB reconstruction separately; do not promise continuous physical subpixel motion with nearest sampling alone.

CPU rasterization on desktop and browser (JSPI/Asyncify), native drawable resolution, independent subpixel sprite/camera/terrain/parallax, optional prediction and zoom. CPU + GL/WebGL palette presentation is allowed; GPU scene rasterization is disabled. Preserve original artwork, ordered indexed LUT effects and selectable exact legacy parity. No global framebuffer shift as a substitute for layer motion. Preserve 33 ms ticks, original gameplay order, RNG, activation, collision, input-to-tick assignment, demos and network checksums. Simulation is authoritative; Presentation derives visual state inside frame loop; Renderer draws only. Keep one thread, existing Smooth and ff_render API; no competing command stream. Follow CLAUDE.md including stale layout rules. Never change goldens to hide regressions.

## Baseline
- [x] CPU strict GPU and sprite diagnostic activation disabled (e9e3ba3).
- [x] Pages CPU variant /cpu/ configured (345ed8c).
- [x] Simulation_step, render_frame, builder-disabled gather, visual preparation, radar and lightning separation exist; not accepted until replay tests.
- [x] SurfaceStorage/View, Command, Backend, CpuBackend, Queue and legacy sprite adapter exist; fractional geometry is not yet implemented.
- [ ] Verify CI and real browser runtime. At inspection CI 46304764137 and Pages 46304764169 in progress. Other branch Pages workflows may overwrite /cpu/; coordinate deployment only with explicit permission to edit those branches.

## Implementation checkpoint — 2026-11-29

- [x] CPU-0 shared RLE/FLC alignment and offset fixes extracted from bdd717b into [9257497](https://github.com/mrazmichal/firefight-smooth-mod/commit/92574976151e75d9e44de3ffb5c66b213e58408a). Current CPU file blobs matched source parent; RLE Buffer uses a fixed allocation, so retained write pointers do not move. Full sprite/demo/golden/sanitizer verification pending.
- [x] CPU-3 groundwork [fe4e63d](https://github.com/mrazmichal/firefight-smooth-mod/commit/fe4e63d9b43caf359461de4b28a97463c543fd59): extracted Smooth::visual_position using the same resolver as legacy object_shift; added drawable_view to the existing geometry helper, expanded existing geometry test with 1080p/1440p/2160p, common camera/object motion, negative origins and odd drawable sizes. No change to raster dispatch, frame scheduling or defaults. Compilation and test results pending.
- Pages run 46304764169 succeeded for e9e3ba3, but browser runtime not independently tested; newer builds not yet accepted. Keep CPU-0/1 regression gates open before enabling native rasterization. Next: inspect CI failures/results, verify existing geometry fixture, then extend canonical CPU commands and per-plane phase helpers without changing rAF/pacing.

- [x] CPU-4 groundwork [e976b26](https://github.com/mrazmichal/firefight-smooth-mod/commit/e976b2603509b9828ecb6dcee9a5446f3dfe06a1): extracted backend-independent phase and R6 background/clipping helpers into 1sp_visual_phase.h; prepared each plane's sampling residual from the actual integer raster camera and unrounded visual camera, exposed guarded read-only Smooth::prepared_plane_sample_offset; added phase, clamp and clipping tests to existing geometry fixture. No raster dispatch or pacing change. Tests pending. Next implement fractional indexed CPU sprite command and exact coverage/LUT fixtures before wiring live Screen calls.

## Ordered work
### CPU-0: runnable baseline
- [ ] Verify unchanged native and Node regressions, all original and golden demos. Verify shared shutdown and level snapshot bounds repairs with ASan/UBSan.
- [ ] Build JSPI and Asyncify; add actual browser smoke (Ready, Play, first frame, nonblank image, level1 demo completion, exit/restart, console errors, missing assets). Test CPU+GL and gl=0, IndexedDB, audio, keyboard/mouse, fullscreen and resize. Verify Chrome/Firefox/Safari where supported; report gaps.
- [ ] CPU acceptance independent of strict GPU gameplay tests. Record commit and logs. Confirm deployed /cpu/ artifact matches tested revision.

### CPU-1: validate the existing simulation/presentation split (not a rewrite)
- [ ] Audit draw callees for mutations, RNG, event consumption; use extraction checklist. Verify builders, traversal, activation camera, detail/pause/menu gates, layer 9, checksum boundary and tick order. Verify lightning, flash, fog and animation lifetime independent of rendering.
- [ ] Add per-tick input, RNG index, checksum, wider state and builder trace. Compare same tick inputs at zero, 30/60/120/144/240 FPS and irregular cadence; exercise mission_render_every and real timed path, not just fast/headless. Test network and focus/pause. Preserve old timing protocol.

### CPU-2: canonical renderer
- [ ] Complete needed CPU commands, preserve FIFO painter order, both LUT orientations, coverage/index zero, shadow copy and alias semantics, glyphs, FLC, HUD, capture, clipping and stride. Keep legacy walker independent parity oracle; collision never follows visual transforms.
- [ ] Audit all Screen call sites, direct writes and temporary views. Avoid unnecessary copies/allocations in CPU dispatch. Add mixed command and nested-view fixtures.

### CPU-3: native drawable projection
- [ ] Extract R5 drawable_view, ViewTransform and Smooth::visual_position; move pure math into shared presentation geometry. Keep signed 16.16 until camera subtraction; project once to physical drawable excluding letterbox, without double Screen::k.
- [ ] Separate original art grid, logical world and output size; native CPU indexed target at actual drawable dimensions, including high DPI and widescreen. Nearest original texels, exact legacy mode retained. Test 1080p/1440p/4K where practical, clipping, resize, screenshot and input inverse mapping.

### CPU-4: subpixel sprites, camera and parallax
- [ ] Extract feature/subpixel-scrolling pure phase math, visual anchors, per-plane transforms, backdrop/fog/cloud paths, draw inventory and subpixel_vectors. Extract R6 background_residual, clip_copy, gather/wrap/guard math and gpu_terrain_math_test. Adapt to current Smooth and ff_render, never overwrite updated simulation files wholesale.
- [ ] Implement fractional CPU sprite/terrain sampling at native output pixels (original crisp texels; no interpolation of palette indices). Independent world, per-plane, object and marker transforms from one visual camera; preserve original layer coefficients, wrap, clipping, effects and draw order. No global framebuffer shift. Port reference fixtures; test controlled fractions, stationary stability, sub-texel motion, negative coordinates, tile seams, fog/cloud/night/shadow and UI anchors.
- [ ] Keep optional RGB reconstruction after palette resolution separate, deferred until crisp native mode works. Do not import GPU tile-binned shader or parallel recording API.

### CPU-5: preserve and verify existing independent FPS and lifecycle

**Performance guard — requestAnimationFrame (rAF): do not change the existing web scheduling/pacing by default.** Verified project history: [3dc997d](https://github.com/mrazmichal/firefight-smooth-mod/commit/3dc997d0ca6099da2ff5bc4756f6e37fec02b363) disabled the browser refresh wait in Smooth::frame_due (`wait=0`); [5f915fc](https://github.com/mrazmichal/firefight-smooth-mod/commit/5f915fc15d6e939bfcd016979643e1d3b1a8fddc) restored it because web performance decreased. [12b2973](https://github.com/mrazmichal/firefight-smooth-mod/commit/12b2973dc56531dbbc57b6b364e840100ed0cc03) changed browser yield threshold from 10 ms to 50 ms normally / 5 ms in waits, reused MessageChannel and changed frame callback handling; [fa9baa4](https://github.com/mrazmichal/firefight-smooth-mod/commit/fa9baa479d2d313da54668848531ddb012dcc3e4) reverted the bundle because web locked to 30 FPS. The individual causal mechanism is not isolated. Optional `?rafloop=1` experiment [16b47b5](https://github.com/mrazmichal/firefight-smooth-mod/commit/16b47b5f1f3b7350ec2582f0398e4c239c5f5796) was also removed from browser.cpp by [2655847](https://github.com/mrazmichal/firefight-smooth-mod/commit/26558474cf886289df75caca734ad2e68a26b067); its removal alone does not establish a measured FPS regression. Preserve the independent queue fix [1eafbcf](https://github.com/mrazmichal/firefight-smooth-mod/commit/1eafbcfcfb165d1fb80b833ef0ff8be5eb7405ec): skip idle wait when queued events can be consumed, except network synchronization. Treat the current implementation and queued-event guard as the baseline. Do not cherry-pick the historical rAF prototype or introduce another rAF loop/wait as part of native resolution, subpixel, prediction or zoom work. The historical branch is a diagnostic reference only.
- [ ] Investigate rAF only for a reproducible, measured pacing defect. Before any change, inspect both historical attempts and their reverts, identify the regression mechanism, and establish a real-browser baseline. Compare identical scenes, inputs, drawable sizes and refresh rates on the same browser/hardware, for JSPI and Asyncify; record delivered FPS, missed refreshes, frame interval p50/p95/p99, tick/render/present CPU time and simulation invariants. Check 60 Hz and high-refresh displays (including 120/144 Hz where available), focus/hidden-tab recovery, pause/menu/network gates and queued-event behavior. Reject or revert any change that reduces throughput or worsens pacing beyond measurement noise; do not use headless/fast replay alone as evidence. No double refresh wait, altered event-to-tick assignment or suspension inside catch blocks. Require a dedicated reviewed patch with before/after evidence, separate from feature work.
- [ ] Verify independent FPS, stable pacing, title/mission/statistics/menu transitions, FLC, sound, resize/fullscreen, screen-space HUD and screenshot raw/gamma semantics. Measure frame and tick time separately.

### CPU-6: active prediction
- [ ] Extract feature/active-prediction detached Myship::predict_visual, non-consuming live input, Smooth modes and error telemetry. At most one-tick horizon, coherent camera/ship, snap correction and no speculative gameplay events. Disable for demos/network/pause/menu/focus/shake/unusual modes/controller until validated. Compare endpoint errors and latency at matching timestamps, unchanged authoritative traces.

### CPU-7: zoom-out
- [ ] Extract docs/zoom-out-plan read-only expanded gather, fog/night coverage and tests. 100% legacy extent, 150% = 480x300 vs 320x200, output remains physical drawable. Separate HUD, world markers, input mapping; never expand activation/collision/RNG. Document dormant-object pop-in or cap extent. Test continuous zoom, wide view, mixed network zoom and checksums.

### CPU-8: performance
- [ ] Measure representative scenes on desktop and browser at legacy/native sizes. Collect frame median/p95/p99, simulation/render/present time, allocations, memory, pixel work and dropped frames. Optimize clipped spans, decoded sprite reuse, LUTs, scratch buffers and avoid redundant draws only with parity fixtures. No target FPS promises without measurements.

### CPU-9: acceptance
- [ ] All unchanged native/Node title/sprite/data/input goldens, original and golden demos, LAN/relay tests; real browser JSPI/Asyncify smoke and mission play. Verify smooth modes, native/legacy, widescreen, zoom/prediction gates, cadence invariance, lifecycle, performance and no GPU scene activation. Document platform limitations. No merge or new feature default before relevant gates pass.

## Source extraction map (pinned audit/current tips)

Read the original [subpixel design](https://github.com/mrazmichal/firefight-smooth-mod/blob/76b6507639c12bdf5fd0398b37f374b25f2a5053/docs/subpixel-scrolling-plan.md), [implementation evidence](https://github.com/mrazmichal/firefight-smooth-mod/blob/76b6507639c12bdf5fd0398b37f374b25f2a5053/docs/subpixel-scrolling-implementation.md), [R5 report](https://github.com/mrazmichal/firefight-smooth-mod/blob/4c782b9fe52113734bc03eaa8597aaf6c79a8bbf/docs/gpuConversion5-report.md), [R6 report](https://github.com/mrazmichal/firefight-smooth-mod/blob/fbb7ce34bb6a04eab13ead67dfbec9ab55ce071d/docs/gpuConversion6-report.md), [prediction design](https://github.com/mrazmichal/firefight-smooth-mod/blob/2224c18148b3e0f9ebb68b2a95b17c76dffd5ebd/docs/active-prediction-and-snap-correction.md) and [zoom design and implementation updates](https://github.com/mrazmichal/firefight-smooth-mod/blob/d3e40b2fcffb322cd7f36f6c35362ea311d90ae5/docs/zoom-out-plan.md). Current CPU Smooth::frame_due already uses display refresh, Smooth::screen_pixels/plane_pixels/set_fine still quantize visual coordinates. For each plane use exact m*C*s and actual rounded raster camera r, geometry residual r-m*C*s (sampling sign reversed). Project independent object position minus camera once; do not apply a full camera residual on top of already camera-relative geometry. Preserve stationary alignment. Zoom branch includes actual expanded gather and separate HUD scratch composition, not merely documentation; adapt to native output without making scratch enlargement the final architecture.


- feature/subpixel-scrolling @ 76b6507639c12bdf5fd0398b37f374b25f2a5053: 1sp_subpixel.h Phase/from_raster/plane_phase and indexed apply; smooth.cpp/h, world.cpp, neutral.cpp, 1sp_subpixel_record.cpp/h inventory, tests/subpixel_vectors.cpp. Prior 56968ab CI 46284894719 presented 144/144 frames in a time-limited level1 GPU smoke, zero fallback; see the branch implementation report. GPU prototype evidence, not CPU native acceptance. Do not import shader or competing capture stream.
- gpuConversion5 @ 4c782b9fe52113734bc03eaa8597aaf6c79a8bbf: 1sp_gpu_geometry.h ViewTransform/drawable_view; Smooth::visual_position; geometry tests. No gpu_fractional_demo.
- gpuConversion6 @ fbb7ce34bb6a04eab13ead67dfbec9ab55ce071d: 1sp_gpu_terrain_math.h background_residual/clip_copy; neutral/world/smooth changes; terrain tests. No GPU preview/cache.
- feature/active-prediction @ 2224c18148b3e0f9ebb68b2a95b17c76dffd5ebd: detached forecast, input, telemetry; audit newer changes before extraction.
- docs/zoom-out-plan @ d3e40b2fcffb322cd7f36f6c35362ea311d90ae5: gather, viewport, fog/night and regression work; audit tip before extraction.
- feature/web-raf-mission-pacing @ b08a5431d62f06dc4ff611c52fc48e0b0319346f: historical diagnostic reference only (1ee_main.cpp and smooth.cpp pacing); do not import by default. Follow CPU-5 rAF performance guard.
- gpuConversion7/10: relevant font/capture and regression harness, already partly integrated. See deferred GPU plan for full provenance. Extract small logical patches rather than merge whole branches.

## Follow-up inventory — 2026-11-29

Compared remaining branch histories against CPU head 375387e; source branch tips unchanged except gpuConversionIntegration now bdd717b. This is a history/file inventory and selective code/report review, not a full line or runtime audit.

- **P0 shared correctness:** [bdd717b](https://github.com/mrazmichal/firefight-smooth-mod/commit/bdd717b5a74ce83ac0ed928bb75b1e92520f114d) contains CPU-relevant UBSan alignment repairs in 1sp_flic.cpp (odd-offset word runs via memcpy) and 1sp_lreb.cpp (packed RLE count/length writes and full-width offset). Extract these two changes separately after reviewing buffer lifetime and format; verify sprite_build, golden title, demo and sanitizer tests. Leave GPU parity workflow changes deferred; reuse difference masks/bounding boxes for CPU regression diagnosis if useful. Upstream reports df3491a title shutdown and full level1 replay succeeded in GPU diagnostics, but image parity still failed and alignment findings remained.
- **CPU presentation lifecycle (R8):** review gpuConversion8 @ 69e1d64, 1sp_renderer_config.h, 1sp_renderer_lifecycle.h, renderer_config_test.cpp, renderer_lifecycle_test.cpp and browser context restoration. CPU + GL still needs WebGL context loss/recovery, generation-safe texture recreation, zero-sized drawable handling and resize/fullscreen. Test WEBGL_lose_context with CPU-authoritative pixels, retain SDL path; do not enable GPU probes or GPU/auto selection. Configuration must distinguish CPU rasterization from GL presentation.
- **Timing:** codex/skip-queued-event-wait @ 1eafbcf is already an ancestor; preserve its queue guard. smooth-scrolling-timing @ 39f2e24 is documentation only; its measured 60 Hz queue fix and rAF prototype are historical evidence, not current high-refresh acceptance. Review feature/web-raf-mission-pacing against current code only for a reproduced defect, under the CPU-5 rAF performance guard; do not alter existing pacing by default. Measure tick due/consumed timestamps, alpha and camera position after stalls/pause/focus. Current compat/browser.cpp already uses a 100 ms timer alongside rAF; test hidden-tab behavior and cancel losing callbacks if necessary, not a rewrite.
- **Prediction:** latest feature/active-prediction tip includes local browser telemetry panel/CSV, endpoint error relative to constant-velocity baseline, signed ship/camera and relative-screen errors, heading wrap, correction p95/p99, discard counts. Reuse metrics and UI if appropriate; do not count multiple rendered forecasts per tick as independent samples.
- **Verification:** existing tests/renderer_smoke.py already has Playwright browser level1 fast replay, first frame, sync and GL evidence; extend rather than rebuild (timed smooth=2, gl=0, actual nonblank capture, resize/context recovery, restart and real browsers). R10 trace adapter still needs real per-frame sequence/tick/fraction and distinct tick/render timings. R7 font/capture distinctions and R3 asset invalidation/R4 exact indexed operations remain CPU correctness references; reuse existing implementations where present. R9 atlas/batching is GPU-only; use bounded decoded asset caches and clipped CPU work only after profiling.
- **Deployment:** main @ 7f000fa has four unique Pages-only commits; compare deployment policy before changing workflows. experimental/mission-render-separation adds only Pages workflow; no missing engine code. Other branches' deployment can remove /cpu/ unless coordinated.
- **No extraction needed:** combined, widescreen-support, subpixel-rendering, feature/gpu-renderer, gpuConversion2, codex/skip-queued-event-wait, all three claude/project-thread branches and smooth-cpu are ancestors. experimental/active-prediction is documentation only. R1/R3/R4 have unique GPU-focused commits; no additional CPU feature identified. R5/R6/subpixel/zoom/prediction remain primary feature sources. No whole-branch merges.

## Verification commands
```sh
cmake --workflow --preset linux-gcc
cmake --workflow --preset node-emscripten
cmake --preset web-emscripten
cmake --build --preset web-emscripten-release
python3 -m http.server 8000 -d build/web-emscripten/web/Release
```
Use existing pinned SDK and dependencies. Node is not real browser acceptance. Test served page with normal URL and ?asyncify, gl=0 and demo=level1 as appropriate. Pages: https://mrazmichal.github.io/firefight-smooth-mod/cpu/ (configured, deployment not yet verified).

## Deferred GPU work
Keep existing GPU code inactive; defer strict GPU parity, GPU ownership-only failures, atlas/batching, transfer optimization, GPU context recovery, hardware benchmarking and optional RGB reconstruction. Shared bugs remain in scope. CPU success must not depend on GPU rasterization. Reuse stable presentation/geometry/commands later in GPU integration.
