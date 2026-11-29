# GPU integration audit — source selection and overlap

Audit baseline: [291be2f](https://github.com/mrazmichal/firefight-smooth-mod/commit/291be2f1ca6378cf9588469108d935a44123f026), 2026-11-29. Target: gpuConversionIntegration. Companion to [integration roadmap](gpu-integration-plan.md) and [original acceptance criteria](gpu-renderer-plan.md). This is a source-selection audit, not acceptance sign-off. Preserve original CPU simulation, collision, RNG, activation, input protocol and golden outputs. CPU remains default.

## Method and scope

Compared the target's Git ancestry and changed-file inventories against all 21 referenced branches (10 GPU tasks, 10 additional/historical branches and the common GPU base). Read R1–R10 reports, subpixel/prediction/zoom/timing reports, and selected implementation files (render API, GL readback/effects, Smooth, prediction, geometry, terrain math, subpixel command layout and RAF). Spot-checked identical blobs: R1 gpu_cache_test.cpp and gpu_rle_test.cpp, R4 1sp_gpu_effects.h, R10 renderer_verify.py and renderer_benchmark.py. Not a full line-by-line audit of every file; no builds or runtime tests performed during this audit. Ahead counts reflect ancestry, not unimported functionality; cherry-picked code may already exist.

## Branch inventory and disposition

All source names below link to branches; use the pinned tips in the integration roadmap when extracting and recheck for changes.

| Branch | Ahead of target | Disposition |
|---|---:|---|
| [gpuConversion1](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion1) | 6 | Already imported largely; verify GL/ES readback and fixtures. |
| [gpuConversion2](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion2) | 0 | Ancestor; canonical ff_render surface/command contract. |
| [gpuConversion3](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion3) | 10 | Asset identity/cache largely imported; extract pass boundaries and strict tests, not competing Screen API. |
| [gpuConversion4](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion4) | 4 | Primitives and effects largely imported; fix readback portability and connect backend. |
| [gpuConversion5](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion5) | 22 | Extract fixed-point projection, visual_position, drawable layout and native tests; discard sprites-only diagnostic. |
| [gpuConversion6](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion6) | 2 | Extract terrain/background residuals, wrap/gather order and tests; discard separate cache/preview. |
| [gpuConversion7](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion7) | 2 | Extract glyph masks, region upload, capture and fixtures; adapt hooks to typed commands. |
| [gpuConversion8](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion8) | 8 | Extract configuration, generation/lifecycle, context recovery and tests; do not report probe as active backend. |
| [gpuConversion9](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion9) | 9 | Extract allocator/planner/tests; clipped snapshots and LUT cache after parity tests; actual atlas submission later. |
| [gpuConversion10](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion10) | 4 | Test infrastructure largely imported; wire actual backend trace producer. |
| [feature/subpixel-scrolling](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/subpixel-scrolling) | 27 | Extract exhaustive draw inventory, independent phases, special paths, oracle and tests; optional reconstruction later. |
| [feature/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/active-prediction) | 18 | Extract detached motion, read-only input, Smooth modes and error metrics; reconcile with R5/R6. |
| [experimental/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/active-prediction) | 3 | Documentation only; correction strategies and acceptance ideas. |
| [docs/zoom-out-plan](https://github.com/mrazmichal/firefight-smooth-mod/tree/docs/zoom-out-plan) | 5 | Extract read-only gather, fog/night coverage, capacity and regression tests; not enlarged CPU framebuffer as final GPU design. |
| [experimental/mission-render-separation](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/mission-render-separation) | 1 | Pages workflow only; no new engine code to import. |
| [feature/web-raf-mission-pacing](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/web-raf-mission-pacing) | 1 | Review 1ee_main.cpp and smooth.cpp patch; avoid duplicate refresh pacing and preserve event ordering. |
| [smooth-scrolling-timing](https://github.com/mrazmichal/firefight-smooth-mod/tree/smooth-scrolling-timing) | 1 | Documentation only. |
| [subpixel-rendering](https://github.com/mrazmichal/firefight-smooth-mod/tree/subpixel-rendering) | 0 | Ancestor; do not merge. |
| [widescreen-support](https://github.com/mrazmichal/firefight-smooth-mod/tree/widescreen-support) | 0 | Ancestor; do not merge. |
| [combined](https://github.com/mrazmichal/firefight-smooth-mod/tree/combined) | 0 | Ancestor; do not merge. |
| [feature/gpu-renderer](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/gpu-renderer) | 0 | Common GPU base ac07d8b; do not merge. |

## Overlap resolution

| Concern | Competing sources | Canonical choice |
|---|---|---|
| Commands | R2/R3/R5/R6/subpixel | ff_render::Command and Backend; no parallel production command streams. |
| Assets | R2/R3/R5/R6/R9/subpixel | R2 shared identity + R3 revisions/cache + R9 atlas later. |
| Coordinates | R5/R6/subpixel/prediction/zoom | Extend Smooth; single presentation state and world/UI transforms. |
| Composition | R1/R4/R5/R6/subpixel | Ordered indexed scene, original LUT operations; optional RGB reconstruction after palette resolve. |
| Copies | R2/R4/R6/subpixel | R2 root/view ownership + R4 exact traversal. |
| Effects | R4/R6/R9 | R4 correctness, R9 clipped scratch and LUT cache. |
| UI | R7/subpixel/zoom | Typed glyph/primitive commands, screen-space transform separate from world. |
| Timing | Smooth/RAF/prediction | One presentation clock; existing authoritative scheduler. |
| Recovery | R3/R5/R6/R8/subpixel | R8 strict lifecycle and safe frame-boundary recovery. |
| Tests | R1–R10/subpixel/zoom | R10 orchestration plus imported exact indexed fixtures. |

## Specific extraction notes

- R1/R4: current integrated readback uses RGBA_INTEGER/UNSIGNED_INT everywhere; R4 distinguishes desktop RED_INTEGER/UNSIGNED_BYTE and ES RGBA_INTEGER/UNSIGNED_INT. Consolidate both readback entry points and test odd widths, top-down orientation and actual drivers. R4 already contains bounded ordered shcopy spans and real walker fixtures. Integration now uses memmove for opaque same-row overlap; keyed copies retain ascending pixel order.
- R2/R3: preserve SurfaceStorage, SurfaceView, Queue, CpuBackend, shared asset revisions and six-slot phase key convention. Current tryGpuSprite is a per-command seed/draw/readback transaction, useful only as temporary parity diagnostic. Replace it with explicit pass begin/execute/end and one GPU-owned scene. Audit asset mutation, context generations, nested clipping, padding, aliases and direct CPU borrows. Never send collision mode 7 to GPU. Do not copy R3's competing Screen::gpu_sprite_pass_begin/end interface.
- R5: extract drawable_view in 1sp_gpu_geometry.h and Smooth::visual_position, preserving signed 16.16 camera subtraction before float conversion. Original hires art is two texels per world unit. Do not apply Screen::k twice. Preserve legacy integer reference and physical drawable target, excluding letterbox. Port 1080p/1440p/4K fixtures, not gpu_fractional_demo or temporary textures.
- R6: extract 1sp_gpu_terrain_math.h background_residual and clip_copy; reconcile per-plane transforms with subpixel branch. Keep Level::look_at static draws interleaved with View::run, preserve snow/fog/cloud/tool modes and read-only gather. No duplicate terrain cache or gpu_terrain preview.
- R7: exact generated glyph masks, index-zero ink, strided region uploads, explicit capture. Preserve distinct raw-palette Screen::capture and gamma-correct VD_sdl::dump_frame semantics; keep CPU FLC decoder authoritative and upload changed decoded regions. Replace temporary hooks with common commands/ownership.
- R8: renderer=cpu|gpu|auto and strict selection; actual backend evidence, generation invalidation, resize and browser context loss. Never upload stale CPU bytes after GPU ownership; strict fails rather than silently falling back. Headless/Node CPU.
- R9: atlas allocator is metadata only; batch planner not actual GL submission. Extract tests first. Implement page textures, pin/release, generations and ordered compatible batches after correctness. Dependent effects are barriers. Current scene_effect snapshots full scene and uploads LUT every call; R9 has clipped bounds and byte-comparison LUT cache, useful early with exact parity fixtures.
- R10: reuse existing verification scripts; add actual renderer trace adapter, per-frame transfers/draws/cache/memory counters, real captures and phase timings. Extend tick-only trace schema for multiple presentation frames per tick. Never label synthetic traces or Mesa as physical GPU performance.
- Subpixel: 1sp_subpixel_record.h defines another 64-byte packed command layout for tile-binned 4x sampling; use inventory and oracle, not a second production stream. Preserve special backdrop/fog/cloud/marker offsets, both LUT orientations, ordered copy and font coverage. Optional reconstruction blends resolved RGB, never indices. Reported Mesa synthetic parity is not real gameplay acceptance; initial smoke presented only 133/343 GPU frames due to capture limits.
- Active prediction: feature branch has Myship::predict_visual, detached movement state, Vkey live input and Smooth presentation modes 0 interpolation/1 extrapolation/2 active prediction. Anticipates steering before forecast integration deliberately; not exact next tick. Preserve one-tick horizon, coherent ship/camera, snap baseline, no speculative gameplay, disable gates for demo/network/pause/menu/focus/shake/unusual modes/controller. Port telemetry and measure endpoint error at matching times. Experimental branch is design only; later evaluate correction smoothing independently.
- Zoom: 150% means 480x300 vs 320x200, 2.25x area and 2/3 apparent sprite size. Port both-axis read-only gather, fog/night edge handling and tests; GPU target stays at physical drawable size. Separate HUD/markers and input mapping. Never expand activation, collision or RNG; document dormant-object pop-in or cap viewport. Reported GCC/Clang/Node pass on zoom checkpoint is not integrated verification.
- RAF: feature patch drains queued events and avoids double refresh pacing in timed browser single-player missions. Compare current Eem::queued guard before applying; preserve pause/menu/network restrictions and event-to-tick assignment. Historical mission separation branch has no unique engine code.

## Ordered implementation and gates

1. Stabilize baseline: fix CI, reconcile GL/GLES readback, run CPU goldens, surface and strict GL fixtures. Latest run 46287699250 was in progress during audit; earlier runs failed or were cancelled. No verified integrated baseline yet.
2. Canonical GpuBackend: explicit begin/end, root/view/clip validation, ordered clear/rect/effect/copy/sprite and shcopy, safe failures, synthetic CPU/GPU comparison. Integrate R8 pure lifecycle contracts early. Remove per-sprite transfer diagnostic once equivalent pass works.
3. Complete indexed parity gameplay: R6/static and dynamic plane order, subpixel capture inventory, R7 fonts/UI/transition/capture, explicit temporary sources, one GPU-owned scene with no routine full-frame transfers. Strict real demo and indexed frame comparison.
4. Native smooth: R5/R6/subpixel shared fixed-point projection and layer phases; physical drawable; nearest original texels, stable stationary objects and correct camera/parallax. Design viewport early.
5. Lifecycle and pacing: actual renderer selection, resize, fullscreen, context loss, web RAF and deterministic event ordering.
6. Prediction: port feature branch into shared presentation state; measure correction and responsiveness; keep simulation unchanged.
7. Zoom: read-only gather, HUD separation, inverse input mapping, wider/taller viewport and deterministic regressions.
8. Performance: atlas/batches, clipped scratch, LUT cache, real trace adapter and hardware benchmarks. Optimize only with indexed parity.
9. Optional subpixel reconstruction: adapt existing shader to canonical commands; compare quality/cost with native crisp mode.
10. Final matrix: GL/GLES/WebGL/Node, original/golden demos, mixed renderer multiplayer, screenshots, motion, context recovery and hardware timings. No golden edits to hide regressions.

Parallel work: Core owns 1sp_render.h/.cpp, 1sp_scr1.cpp and 1sp_gl.cpp; Motion owns Smooth/world/view transforms; UI owns font/capture; Lifecycle owns config/RAF; PredictionZoom prepares detached state and viewport helpers; Performance owns independent allocator/tests/traces. Integrator coordinates 1sp_vdrv.cpp, neutral.cpp and CMakeLists.txt. Do not blindly merge entire branches or introduce incompatible production interfaces.

## Definition of done

Complete GPU rasterization, no recurrent full-frame transfers, exact indexed parity in legacy mode, native sub-texel movement, original palette effects, all UI/video/capture paths, prediction/zoom isolated from simulation, strict mode without hidden fallback, deterministic demos and mixed multiplayer, desktop/browser context recovery, and measured performance. Original R1–R10 acceptance criteria remain binding.

## Audit limitations

No full local checkout, exhaustive line audit or runtime validation performed for this research. Branch reports include partial/unverified implementations; their claims are not integrated results. Decisions above prioritize reuse and correctness over immediate visual feature activation. Recheck branch heads and latest CI before each extraction.
