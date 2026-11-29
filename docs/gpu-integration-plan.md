# GPU renderer integration and presentation roadmap

Status: active integration, **not acceptance-ready**. Updated 2026-11-29. This document is the handoff for all subsequent agents. Read [CLAUDE.md](../CLAUDE.md) and the original [GPU renderer plan](gpu-renderer-plan.md), especially sections 0, 11 and 13. Original R1–R10 acceptance criteria still apply.

Repository: [mrazmichal/firefight-smooth-mod](https://github.com/mrazmichal/firefight-smooth-mod). Target: [gpuConversionIntegration](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversionIntegration). Common implementation base: [ac07d8b](https://github.com/mrazmichal/firefight-smooth-mod/commit/ac07d8bae4856c70eae36f74dd807ac45a1551e8) on [feature/gpu-renderer](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/gpu-renderer). Do not merge into main or alter original agent branches. Links below point to moving branches; pinned commits record the inspected source versions for reproducibility. Re-check branch diffs before extraction, especially if the branch moved.

See [source-selection and overlap audit](gpu-integration-audit.md) for verified ancestry, selective extraction decisions, overlap matrix and implementation ordering. The audit complements this roadmap and does not replace original acceptance gates.

## 1. Product goal and invariants

Render the complete original game using an indexed GPU scene at native drawable resolution. Move objects and camera fractionally relative to original artwork texels, with crisp nearest sampling and exact palette-dependent operations. Support legacy parity independently of native smooth mode. Do not merely upload a CPU framebuffer or overlay a subset of objects and call it GPU gameplay.

Keep original CPU simulation, collision, AI, activation, RNG, timing, demo and multiplayer protocol authoritative and unchanged. CPU remains default until acceptance gates pass. GL 3.3 / GLES 3.0 / WebGL 2; Node/headless remain CPU. No recurring full framebuffer upload/readback during GPU gameplay (explicit capture, dynamic assets and documented transition transfers are separate). Preserve painter order, clipping, coverage of palette index zero, RLE mirrors, LUT orientation and alias semantics. No silent fallback in strict GPU mode.

## 2. Source inventory — ten GPU branches

| Source branch | Pinned tip | Reusable work | Integration status / next action |
|---|---|---|---|
| [gpuConversion1](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion1) — R1: GPU prototype and strict tests | [302843b](https://github.com/mrazmichal/firefight-smooth-mod/commit/302843b149335211770b32a716d971d2afa9491f) | Raw indexed readback, desktop/ES shader variants and clipping/LUT fixtures. | Imported at ce3c90d; CI verification pending. |
| [gpuConversion2](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion2) — R2: Render API and surfaces | [a1bad7e](https://github.com/mrazmichal/firefight-smooth-mod/commit/a1bad7e9e31d3005d0126a1e4c3a662a3bc97c08) | SurfaceStorage, SurfaceView, ordered commands and CPU reference adapter. Canonical architecture. | Merged at 93fb4b9 (PR #8); live dispatch is still CPU. |
| [gpuConversion3](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion3) — R3: Sprite assets | [2fbeaff](https://github.com/mrazmichal/firefight-smooth-mod/commit/2fbeaffa8cf20f3b5e0e567b747f32c9510da7b7) | Bounded RLE, asset identity, revisions, texture cache and lifetime. | Partial at 66c53de: unified identity and cache; live GPU sprite dispatch remains. |
| [gpuConversion4](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion4) — R4: Primitives and effects | [0c39d62](https://github.com/mrazmichal/firefight-smooth-mod/commit/0c39d627af01d0e607d1728c50f0a5c2478360e8) | Clear, plot, rectangles, copies, shcopy and LUT modes; legacy walker tests. | Imported at 49d2ad7; duplicate GL loader fixed at 304575a; verify all semantics. |
| [gpuConversion5](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion5) — R5: Native smooth rendering | [4c782b9](https://github.com/mrazmichal/firefight-smooth-mod/commit/4c782b9fe52113734bc03eaa8597aaf6c79a8bbf) | Fixed-point projection, Smooth::visual_position, native drawable layout and motion fixtures. | Extract reusable math and real object hooks, not sprites-only diagnostic. |
| [gpuConversion6](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion6) — R6: Terrain and parallax | [fbb7ce3](https://github.com/mrazmichal/firefight-smooth-mod/commit/fbb7ce34bb6a04eab13ead67dfbec9ab55ce071d) | Layer/background transforms, gather order, wrapping and fractional residuals. | Extract transforms, not independent terrain preview or separate cache. |
| [gpuConversion7](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion7) — R7: UI, fonts, FLC, capture | [10154d9](https://github.com/mrazmichal/firefight-smooth-mod/commit/10154d9ed43951a2b6e08e34ff1f61f1cda0cbb4) | Glyph masks/cache, palette-aware UI operations, explicit video upload and capture hooks. | Connect actual HUD, menus and capture to canonical surfaces. |
| [gpuConversion8](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion8) — R8: Configuration and lifecycle | [69e1d64](https://github.com/mrazmichal/firefight-smooth-mod/commit/69e1d64c2aaa4a55b879f6baf263c6f46fd9f59d) | Renderer selection, strict mode, GL capability probe, resize and context loss. | Wire actual backend activation; do not report a probe as live GPU rendering. |
| [gpuConversion9](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion9) — R9: Performance | [5003c5b](https://github.com/mrazmichal/firefight-smooth-mod/commit/5003c5be5af9ecd536989a9d64cc4fb3e3664fb0) | Atlas allocator, batching planner, clipped snapshots and LUT cache. | Wire actual page textures and ordered GL batching after correctness. |
| [gpuConversion10](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion10) — R10: Regression and benchmarks | [fa1cabe](https://github.com/mrazmichal/firefight-smooth-mod/commit/fa1cabe58af5dfbd1005af3eef32721545b0e05f) | CI, smoke tests, raw frame comparison and benchmark runners. | Imported at ce3c90d; runtime trace provider and true GPU tests still needed. |

Original reports (even if not imported locally): [R1](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion1/docs/gpuConversion1-report.md), [R2](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion2/docs/gpuConversion2-report.md), [R3](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion3/docs/gpuConversion3-report.md), [R4](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion4/docs/gpuConversion4-report.md), [R5](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion5/docs/gpuConversion5-report.md), [R6](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion6/docs/gpuConversion6-report.md), [R7](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion7/docs/gpuConversion7-report.md), [R8](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion8/docs/gpuConversion8-report.md), [R9](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion9/docs/gpuConversion9-report.md), [R10](https://github.com/mrazmichal/firefight-smooth-mod/blob/gpuConversion10/docs/gpuConversion10-report.md).

## 3. Additional presentation branches

| Source branch | Pinned tip | Use in integration |
|---|---|---|
| [feature/subpixel-scrolling](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/subpixel-scrolling) | [56968ab](https://github.com/mrazmichal/firefight-smooth-mod/commit/56968ab549dc66e76fbfe676dd455c773ef1e4f2) | Ordered scene capture, independent layer residuals, special backdrop/fog/cloud/marker paths, reference replay. Extract these first; evaluate 4x sample-grid RGB reconstruction later. [Design/report](https://github.com/mrazmichal/firefight-smooth-mod/blob/feature/subpixel-scrolling/docs/subpixel-scrolling-implementation.md). |
| [feature/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/active-prediction) | [3f6499a](https://github.com/mrazmichal/firefight-smooth-mod/commit/3f6499a448f7ba801ddcf9858cc30b484620bbe5) | Detached motion prediction from live input; reuse fixed-point movement, keep simulation authoritative and preserve disable gates. Inspect current tip before porting. [Design/report](https://github.com/mrazmichal/firefight-smooth-mod/blob/feature/active-prediction/docs/active-prediction-implementation.md). |
| [experimental/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/active-prediction) | [96053ca](https://github.com/mrazmichal/firefight-smooth-mod/commit/96053ca68833277e963bc42cb3d33577f344dac2) | Alternative prediction and snap-correction design; compare rather than duplicate. [Design/report](https://github.com/mrazmichal/firefight-smooth-mod/blob/experimental/active-prediction/docs/active-prediction-and-snap-correction.md). |
| [docs/zoom-out-plan](https://github.com/mrazmichal/firefight-smooth-mod/tree/docs/zoom-out-plan) | [a4e10b3](https://github.com/mrazmichal/firefight-smooth-mod/commit/a4e10b3b26751012431407f16eaadd297851c17b) | Startup zoom prototype, expanded read-only gather, fog/night handling, regression scenarios. Port viewport logic rather than enlarged CPU framebuffer. [Design/report](https://github.com/mrazmichal/firefight-smooth-mod/blob/docs/zoom-out-plan/docs/zoom-out-plan.md). |
| [experimental/mission-render-separation](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/mission-render-separation) | [4d097dd](https://github.com/mrazmichal/firefight-smooth-mod/commit/4d097dd2cfccf3e6e457740fa0c66454742c12db) | Review render/tick separation experiment; compare with current base before importing. |
| [feature/web-raf-mission-pacing](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/web-raf-mission-pacing) | [b08a543](https://github.com/mrazmichal/firefight-smooth-mod/commit/b08a5431d62f06dc4ff611c52fc48e0b0319346f) | Review browser requestAnimationFrame pacing without changing simulation tick ordering. |
| [smooth-scrolling-timing](https://github.com/mrazmichal/firefight-smooth-mod/tree/smooth-scrolling-timing) | [39f2e24](https://github.com/mrazmichal/firefight-smooth-mod/commit/39f2e24082d073ef50a8d6a4a08ca9e94db5c546) | Historical interpolation/timing reference; audit ancestry before porting. |
| [subpixel-rendering](https://github.com/mrazmichal/firefight-smooth-mod/tree/subpixel-rendering) | [07116d6](https://github.com/mrazmichal/firefight-smooth-mod/commit/07116d68465e49fb74fb082d25d6179e9df0a616) | Historical ancestor of GPU base; reference only unless a missing change is identified. |
| [widescreen-support](https://github.com/mrazmichal/firefight-smooth-mod/tree/widescreen-support) | [b1290df](https://github.com/mrazmichal/firefight-smooth-mod/commit/b1290dfc9d61d9a22d36445c81c64e5c346990ef) | Historical viewport/input handling reference; audit ancestry. |
| [combined](https://github.com/mrazmichal/firefight-smooth-mod/tree/combined) | [5217c0f](https://github.com/mrazmichal/firefight-smooth-mod/commit/5217c0fc4af445152c49b6f50a9c1fc3fbf9b04f) | Historical ancestor of GPU base; do not merge blindly. |

These branches are not all based on the GPU base. Compare ancestry and port specific changes; never replace newer rendering/simulation code wholesale. The active-prediction tip has moved since the earlier document review; inspect its latest delta. Historical branch names are not proof of features missing from the base.

Subpixel report evidence: synthetic Mesa GL/ES indexed-composition tests passed at the reported checkpoint. First real mission smoke reported 133/343 frames presented on GPU (38.8%); sprite capture budget caused fallback. Later interning optimization needs fresh measurement. Use ordered capture and special-path coverage as integration references, not the duplicate CPU render/capture/replay path as final architecture. Native crisp rasterization is the first goal; optional reconstruction must blend resolved RGB, never palette indices.

Prediction report: presentation-only detached state, non-consuming input reads, anticipation of steering is an approximation. Preserve disabled cases (demos, multiplayer, pause, menus, unusual modes, camera shake, unsupported input) until explicitly validated. Record forecast error and correction behavior. The renderer should consume visual state, not predict simulation.

Zoom report: startup prototype and earlier GCC/Clang/Node successes are reported, not verified on this integration branch. Zoom=150 means 1.5x world extent on each axis (320x200 -> 480x300, 2.25x area, 2/3 apparent sprite size). Keep Mp::SX/SY, activation, collision and RNG unchanged. Expand read-only render gathers in both axes; existing simulated objects only. Accept/document spawn pop-in or cap zoom instead of creating entities. Separate world markers from HUD; preserve input protocol and replay mappings. GPU target stays at drawable size.

## 4. Canonical architecture

```text
CPU simulation (fixed ticks, authoritative)
  -> confirmed snapshots + presentation clock
  -> visual state (interpolation / extrapolation / optional prediction)
  -> RenderViewport + CameraTransform + per-layer transforms
  -> ordered render commands, root-relative SurfaceView and asset revisions
  -> CpuBackend (reference) OR GpuBackend (GL/ES/WebGL)
  -> indexed scene / palette resolve / display
```

Use existing ff_render types in source/engine/1sp/1sp_render.h and 1sp_render.cpp. Extend them rather than creating a second command stream. Proposed names PresentationState, PresentationClock, MotionPredictor, RenderViewport, CameraTransform and LayerTransform describe responsibilities, not existing APIs. Prefer extending existing Smooth functions instead of duplicating state.

Coordinate contract:
- Simulation/world: signed 16.16 fixed-point. Subtract camera before conversion to float; no early legacy-grid rounding.
- Original artwork: original texel bounds, coverage and anchors; no double application of Screen::k.
- Legacy parity: resolved integer picture coordinates; preserve CPU behavior exactly.
- World viewport: independent center, extent, zoom and widescreen; derive read-only gather and parallax from same transform.
- Native target: physical drawable dimensions of destination rect; final presentation adds letterbox offsets. Handle noninteger scaling and high DPI.
- Screen-space UI and world-linked markers explicitly distinguish transforms. Maintain mouse/input inverse mapping separately from simulation input format.

Surface/resource contract: root identity and generation; views clip in root-relative coordinates; CPU borrows only when authoritative. Implement GPU ownership and explicit transfers; invalidate handles on context loss. Retain assets/LUT snapshots until commands finish; use shared asset ID, revision, phase, artwork type and definition mirror. Do not key textures by object position. R3 cache IDs reserve six slots per phase in current implementation. Check all mutation and final release paths. Never sort dependent effects or sample a currently attached output texture. Respect CPU legacy copy traversal and overlapping shcopy; reject unsupported cases explicitly rather than silently approximating.

## 5. Ordered implementation gates

### A. Baseline and core backend (P0, next)
- Inspect latest Actions run and fix build failures before importing more overlapping code. Verify CPU goldens, surface tests and strict GL/GLES fixtures; keep Mesa correctness distinct from hardware performance.
- Complete R3: connect canonical asset keys to persistent GPU textures; audit lifetime/mutation and bounds, including queued commands and mirror variants. Preserve CPU walker.
- Implement ff_render::Backend GPU implementation with explicit begin/end and surface mapping; validate root/view/clip and operation types. Start with one parity scene, then actual multi-surface ownership and transfers. Add synthetic CPU/GPU command-stream comparison. No silent CPU fallback.
- Route Screen sprite, clear, rectangle, plot, copy and shcopy through common dispatch where visual-only. Audit direct CPU access and special paths using subpixel ordered capture as reference. Keep collision mode 7 and collision surfaces CPU-only. Address same-row memmove vs R4 copy rejection and overlapping shcopy before parity sign-off.
- Gate: indexed parity for all supported commands, including real assets, nested views, ordered effects, copies and context generations.

### B. Complete parity gameplay (P0)
- Integrate R6 static/background and dynamic object passes in original plane order. Preserve snow/fog/cloud/shadow/tool operations and special draw paths; port subpixel capture inventory and expand missing operations.
- Keep one GPU-owned scene for the entire frame; avoid recurring full-frame transfers. Explicitly handle CPU-authoritative temporary sources and GPU-owned copy sources. Do not install diagnostic gpu_sprite_pass/gpu_terrain/gpu_fractional_demo as final modes.
- Gate: actual complete mission GPU rasterization in strict mode with CPU reference frame comparison and deterministic replay; no silent fallback.

### C. Native smooth projection (P0, design in parallel with A)
- Extract R5/R6 fixed-point math and subpixel independent layer phases, fine origins, markers and special effects. Introduce explicit world/screen coordinate distinction and viewport transform.
- Preserve original texels, nearest sampling, palette and painter order. Draw to native drawable target; present 1:1 inside aspect-correct rectangle. Retain parity mode.
- Gate: real moving objects advance by less than one original texel at suitable resolution; stationary objects stable, moving camera and parallax consistent; native indexed oracle tests at 1080p/1440p/4K, captures and demo sync.

### D. UI, lifecycle and activation (P0)
- R7 glyph/text, HUD, menus, title, palette changes, fades, FLC and capture. Separate HUD layout from world transform before zoom; explicit dynamic video texture update.
- R8 renderer=cpu|gpu|auto, CLI/browser parameters, strict execution, GL probe, context generation, resize/fullscreen and restoration. Keep CPU default; gl=0 respected. Fallback only at a safe boundary with authoritative state or rebuilt frame; never upload stale CPU data.
- Gate: title -> mission -> menu and capture on actual GPU; correct resize/context recovery and strict failure diagnostics across desktop/browser.

### E. Performance (P1 after parity)
- R9 persistent RG8UI atlas pages with bounded allocation and safe eviction, compatible contiguous batches, instanced draws where justified, clipped snapshots, LUT revision caching.
- R10 actual backend trace adapter, per-frame transfers/draw calls/cache/memory counters and median/p95/p99 frame timings. Compare identical scenes/settings, three or more repetitions, report hardware and actual drawable. GPU timings not CPU submission timings.
- Gate: optimized/unoptimized indexed parity, bounded memory, no recurring full-frame transfers and measured performance on real hardware.

### F. Prediction (P1 after C)
- Port presentation-only interpolation/extrapolation/active prediction from the inspected active-prediction branches. Reuse existing Smooth timing and detached fixed-point motion. Keep prediction unrelated to GPU asset keys and simulation.
- Add forecast error, correction/heading continuity, live-input responsiveness tests, fallback/disabling rules. Keep initial demo/multiplayer restrictions.
- Gate: no simulation state or event consumption changes, no unintended RNG/physics calls, visual responsiveness and correction quality measured.

### G. Zoom (P1 after C/D; viewport design early)
- Port read-only gather, viewport extent and overlay coverage from zoom branch. Start fixed startup zoom=100..150; combine with widescreen and map limits. Keep original simulation visibility/activation and collision geometry.
- Separate world markers and screen-space HUD. Verify input mapping, parallax and map edges. Then optional continuous runtime zoom anchored at camera center; avoid framebuffer resize just for zoom.
- Gate: zoom=100 parity, zoom=150 actual expanded world, unchanged tick checksums and multiplayer sync, no gaps/seams, documented dynamic object coverage.

### H. Optional subpixel reconstruction (P2)
- Evaluate finer-grid ordered compositor from subpixel branch as optional rasterization/reconstruction mode. Compare visual quality and cost with native crisp mode. Avoid parallel full CPU rendering in production. Palette lookup before RGB reconstruction.
- Gate: indexed effect correctness, no excessive fallback and acceptable measured performance. Not a blocker for native renderer.

### I. Frame pacing and final validation (P0/P1)
- Audit browser RAF and mission-render separation changes. Preserve simulation tick schedule and event ordering; presentation cadence independent of simulation. Test high refresh, stalls, pause/resume and browser context changes.
- Run full CPU/GL/GLES/WebGL/Node matrix, original and golden demos, LAN/relay mixed renderer and zoom settings, screenshot and motion fixtures; record actual backend and fallback counts.
- Do not change golden hashes to hide regressions. Missing hardware/capability means unverified, not pass.

## 6. Coordination / parallel work

Suggested follow-up branches (not created by this document): gpuIntegrationCore, gpuIntegrationMotion, gpuIntegrationUI, gpuIntegrationPredictionZoom, gpuIntegrationPerformance. Branch from a recorded integration checkpoint. Core owns canonical render API, Screen dispatch, GL backend and cache interfaces. Motion owns Smooth/world/view transforms; UI owns font/capture/config with lifecycle hooks agreed with Core; PredictionZoom owns detached motion and viewport/gather design; Performance owns CI/tests/benchmarks and isolated atlas algorithms. Integrator owns source/CMakeLists.txt, shared 1sp_gl.cpp/h and driver changes until interfaces are stable. Coordinate edits to world.cpp, smooth.cpp, 1sp_scr1.cpp and 1sp_vdrv.cpp.

Core and independent tests can run first in parallel; motion/UI/prediction/zoom can extract pure functions and fixtures before core stabilizes. Wire production paths only against agreed interfaces. Extract/cherry-pick logical changes rather than blind merge of all branches. Keep temporary adapters separate and remove them when canonical paths land. Every checkpoint records changed files, test commands/results, unverified gates, assumptions and follow-up blockers.

## 7. Proposed future settings (not currently all implemented)

```ini
renderer=cpu|gpu|auto
smooth=0|1|2
presentation=0|1|2
sampling=native|subpixel
zoom=100..150
```

Preserve existing semantics and defaults; resolve config precedence with R8. Presentation modes: interpolation, extrapolation, active prediction. Sampling is a proposed option name; zoom denotes extent percentage, not magnification. Do not advertise these options as supported until implemented.

## 8. Current checkpoint and verification

- [93fb4b9](https://github.com/mrazmichal/firefight-smooth-mod/commit/93fb4b9): R2 canonical surface/render API merged via [PR #8](https://github.com/mrazmichal/firefight-smooth-mod/pull/8).
- [ce3c90d](https://github.com/mrazmichal/firefight-smooth-mod/commit/ce3c90d): R1/R10 test infrastructure imported.
- [49d2ad7](https://github.com/mrazmichal/firefight-smooth-mod/commit/49d2ad7): R4 primitives, effects and combined tests imported.
- [304575a](https://github.com/mrazmichal/firefight-smooth-mod/commit/304575a): duplicate ReadPixels loader declaration fixed after [failed CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46285196758).
- [66c53de](https://github.com/mrazmichal/firefight-smooth-mod/commit/66c53de): partial R3 asset range, bounded definitions, cache and invalidation. No live GpuBackend yet. [CI run](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46286102862) was in progress at inspection; re-check before continuing.

R1/R2/R4/R10 imported, R3 partial, R5–R9 not integrated. Imported is not equivalent to tested or complete. Local full checkout/build was unavailable in prior integration sessions; use a configured checkout or GitHub Actions. No successful integrated compile/runtime acceptance is claimed.

Suggested initial verification in configured environment (see CLAUDE.md for prerequisites):
```sh
git fetch origin
git switch gpuConversionIntegration
cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GLES_TEST=ON
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug -R 'gpu_|render_surface|renderer_' --output-on-failure
ctest --preset linux-gcc-debug --output-on-failure
```
Run strict GL tests under a supported display/context; Xvfb/Mesa is correctness evidence only. Record results in this document or a linked checkpoint report. Do not report full project completion before all original acceptance criteria are met.
