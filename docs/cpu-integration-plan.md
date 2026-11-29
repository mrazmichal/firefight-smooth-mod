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
- [ ] Review feature/web-raf-mission-pacing patch against current Eem queued guard. Timed single-player only initially; no double refresh wait, altered event-to-tick assignment or suspension inside catch blocks. Retain Asyncify fallback, focus/hidden tab recovery, pause/menu/network gates.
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
- feature/web-raf-mission-pacing @ b08a5431d62f06dc4ff611c52fc48e0b0319346f: 1ee_main.cpp and smooth.cpp pacing; adapt to current queue guard.
- gpuConversion7/10: relevant font/capture and regression harness, already partly integrated. See deferred GPU plan for full provenance. Extract small logical patches rather than merge whole branches.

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
