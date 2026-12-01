# CPU + GPU integration merge — architecture and milestone plan

The single live execution/status ledger is [implementation_plan.md](../implementation_plan.md). [merge_plan.md](../merge_plan.md) records donor extraction strategy. [AGENTS.md](../AGENTS.md) defines the agent workflow; this document defines architecture and milestone acceptance, not a second checklist.

## 0. Mission and baseline
Deliver a playable modern Fire Fight v1.1 with native GPU rendering, smooth motion, independent display FPS, active local prediction, zoom-out, correct HUD/weather and a reliable CPU compatibility path. Finish one feature at a time. This document supersedes the CPU/GPU historical plans on this branch only.
- Recipient: gpuConversionIntegration @ [0084221](https://github.com/mrazmichal/firefight-smooth-mod/tree/008422136feddc431ebc875fa78b66f5270eb1f9).
- Donor: cpuIntegration @ [6396392](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113).
- Common ancestor df3491aa78289d7e94566373f70f447635e88ffe. Comparison: 160 CPU-only, 132 GPU-only commits. These are pinned sources, not moving targets.
- Target: cpuGpuIntegrationMerge. No changes to main, donor branches or deployment.
- Source audit, not a build or gameplay certification. All implementation phases below are open until actually exercised.

## 1. Architecture for a new engineer
The original game updates its authoritative state every 33 ms: physics, AI, collisions, RNG, network input and object activation. Do not change that contract. A render frame may run more frequently and must only read that state. Smooth derives visual positions, camera and optionally a bounded forecast. A shared viewport maps logical picture/world units to drawable pixels; zoom changes the world extent, not the simulation. The read-only gather collects visible world objects without activating them. Screen emits ordered ff_render commands. The CPU backend writes indexed pixels in memory; the GPU backend executes the same visual semantics in a persistent indexed GL/GLES/WebGL scene. Palette indices are not RGB colors: preserve index zero coverage, ordered lookup tables, shadows and painter order. Palette resolution/presentation happens at the end. Menus/fades use their existing projection; ship HUD is a separate centered pass. Mouse input must invert the displayed world transform, not a different or stale transform.

Ownership boundaries:
- Game/input: source/game/game.cpp, my.cpp/.h, view.cpp/.h, world.cpp/.h, source/engine/1ee. Simulation owns state; prediction only copies state and peeks input.
- Presentation: source/game/smooth.cpp/.h, neutral.cpp/.h, shared 1sp_viewport.h and 1sp_visual_phase.h. One visual camera and phase policy.
- Command layer: source/engine/1sp/1sp_render.h/.cpp, 1sp_scr1.cpp, 1sp_scr2.cpp, SurfaceStorage/View, Backend and ScopedRenderTarget. One command contract, no parallel recorder.
- GPU: 1sp_gpu_backend.h, 1sp_gl.cpp/.h, atlas/cache/effects/geometry helpers; native logical-to-physical adapter. GPU owns visual pixels; no ordinary CPU framebuffer upload/readback.
- Device/presentation: 1sp_vdrv.cpp, 1sp_vide.cpp, 1sp.h. One lifecycle, one renderer selection, one browser pacing mechanism. CPU headless remains independent.
- CPU compatibility: keep legacy CPU renderer. Native CPU is an approved integration deliverable for academic study and reference rendering; preserve legacy CPU as the default.

## 2. Source decisions and current maturity
| System | GPU recipient | CPU donor | Decision |
|---|---|---|---|
| Simulation and render split | Existing | Existing plus shared fixes | Preserve GPU base; port only missing semantics |
| RLE/FLC | Bounded decoder and run metadata already ported | Reference fixes | Compare blobs; do not re-port identical code |
| Renderer configuration | Explicit CPU/indexed/native, conservative auto | GPU activation disabled intentionally | Keep GPU configuration; discard disabling GPU |
| Indexed commands/ownership | Canonical GPU backend and native projection | CPU fractional commands and NativeCpuTarget | Keep GPU contract; use CPU math/semantics as reference, not replacement |
| Native resolution | Experimental real GPU device binding | CPU physical buffer with gated integration | Finish GPU native first; defer native CPU parity |
| Geometry and motion | Shared viewport/phase plus GPU-specific projection | Shared fixed-point math and CPU pixel-center oracle | Keep already shared helpers; import missing fixes only; settle one projection contract |
| Smooth/prediction | Interpolation and native positions; donor forecast absent from inspected Smooth | Detached forecast, non-consuming input, heading, eligibility; validated_prediction=false | Port feature as a coherent unit; expose opt-in after implementation |
| Zoom | Expanded world/HUD scopes, environment and aim work; validated_zoom=false with replay-only override | Gated expanded gather, HUD and aim | Finish existing GPU zoom; compare missing behavior, no second zoom system |
| Weather | Widescreen and fractional/expanded coverage implemented in slices | Wrap and anchor semantics | Keep GPU draw path; port missing semantic corrections only |
| Lifecycle | GPU generation/context loss handling; restart diagnostics | View/Smooth invalidation, recovery patterns | Preserve GPU authority; share common game lifecycle fixes |
| Performance | Opt-in atlas/instancing and counters | CPU timing/frame analysis and CPU span implementation | Retain GPU optimization; import useful lightweight timing only |
| Web | Existing GL/GLES/WebGL, JSPI/Asyncify | CPU-only deployment and diagnostics | Keep GPU web build; do not copy CPU Pages deployment or pacing rewrites |
| Tests | Existing parity, GL and gameplay fixtures | Large native CPU fixture suite | Reuse relevant existing checks; no mass import of CPU-only tests |

Status language: implemented means code exists; usable means the feature can be selected and exercised in ordinary gameplay; accepted means the agreed smoke/invariants pass. Do not equate a compile-time test override with a usable feature.

## 3. Ordered implementation — no parallel feature work
Priority 0 is core, priority 1 completes the user-facing feature set, priority 2 includes the approved Native CPU deliverable, after GPU-first acceptance; other P2 enhancements remain optional. Finish implementation in checklist order; verification may overlap subsequent safe independent steps. A pending CI run is not a blocker unless its result is a real prerequisite. Document actual blockers and do not start unrelated feature rewrites. Use direct semantic diff against pinned donor. Never merge the CPU branch wholesale or cherry-pick all 160 commits.

### 1. Establish one runnable integration base (P0)
Goal: normal CPU and strict GPU modes build and launch from the same revision.
- Compare GPU and CPU shared files (FLC/RLE, viewport, visual phase, View/Smooth, lifecycle and input) by content. Mark already-present fixes as done, not new tasks.
- Fix actual build/config conflicts and missing portability fixes; preserve strict GPU renderer settings and original CPU defaults. Keep Node/headless CPU.
- Keep existing build scripts; do not import donor CPU-only workflows or change deployment.
- Done: build on an available desktop target; launch CPU and strict GPU title/mission. If execution unavailable, record exact limitation and leave phase open.

### 2. Complete indexed GPU rendering and lifecycle (P0)
Goal: title, mission, death/restart, mission transitions and menus render without black screens or hidden fallback.
- Preserve GPU SurfaceStorage authority, ordered commands, palette/LUT effects, RLE modes, glyphs, FLC and shadow/copy ordering.
- Audit remaining direct CPU visual accesses; keep CPU work/collision surfaces independent. Only explicit captures or bounded changed assets may transfer.
- Keep existing restart invalidation/camera rebind; compare donor View/Smooth fixes and apply missing ones only.
- Rebuild GPU scene/resources on resize/context recreation at a safe full-render boundary; abandon old generation, never restore stale CPU pixels. Keep original event loop.
- Done: play mission, die/restart, pause/menu, resize; strict GPU activity confirmed, no unexpected CPU fallback. Existing replay smoke if available.

### 3. Finish native drawable rendering (P0)
Goal: GPU actually draws at drawable resolution instead of magnifying a low-resolution framebuffer.
- Keep NativeCommandBackend and physical indexed root in 1sp_vdrv.cpp. Maintain separate logical art grid, world extent and drawable rect.
- Project canonical commands once; use shared viewport/visual phase where already present. Preserve nested clips, ordered copies, glyphs and shadow semantics.
- Use donor NativeCpuTarget as reference for missing geometry behavior, not as GPU replacement. Resolve actual differences with one documented sampling rule.
- Handle letterbox, high DPI, fullscreen and resize; screenshot physical output explicitly.
- Done: ordinary native GPU mission at 1080p and another available resolution, crisp original art, correct aspect and overlays; no recurring full-frame transfer.

### 4. Finish smooth motion and independent FPS (P0)
Goal: camera, ship, sprites, terrain, background and parallax move coherently at display cadence.
- Keep original simulation_step/render_frame separation and Smooth visual position resolver. Use one camera and fixed-point camera-relative positions before physical projection.
- Integrate only missing donor phase/anchor logic. Apply it to sprites, terrain, backdrop, fog, clouds and snow; avoid double residuals or double Screen::k.
- Keep original tick assignment and RNG; rendering must not consume events or mutate objects. No rAF rewrite unless a concrete measured defect requires one.
- Done: visibly smooth mission at display refresh, no tile seams or relative jitter in representative scenes, original replay remains synchronized.

### 5. Complete zoom-out, HUD and aiming as one feature (P1)
Goal: working opt-in zoom in ordinary gameplay, 100–150%, with matching composition/input.
- Start from GPU expanded-world scope and existing replay override; inspect Video::draw_zoom_world and draw_zoom_hud, world/level gather and input mapping. Do not create another implementation.
- At 100% retain stock view; 150% expands 320x200 reference world to 480x300 before widescreen handling; physical drawable stays unchanged.
- Read-only gather must not change activation, collisions, builders or RNG. Document dormant object pop-in; no simulation expansion.
- Extend terrain/backdrop, fog/cloud, lightning/night and rain/snow coverage to full world. Preserve existing periodic field density and phase.
- Center ship HUD independently of camera at scale 100/zoom (2/3 at 150%); preserve stock menus/fades/overlays. World markers follow world.
- Invert actual composed viewport for mouse aiming including HiDPI, letterbox, resize and transitions. Clamp to valid input ranges, avoid stale zoom; keep UI input stock.
- Replace validation-only gate with a real opt-in once the full feature works; do not enable by default blindly.
- Done: ordinary mission with zoom 100/125/150, widescreen, correct weather/HUD/aim; no simulation changes. Fix concrete visual bugs only.

### 6. Complete active prediction (P1)
Goal: reduce perceived local input latency without changing authoritative state.
- Port donor Myship::predict_visual from my.cpp/.h, Vkey live input from 1ee.h/1ee_kbrd.cpp/1ee_mous.cpp/1ee_virt.cpp, Smooth forecast/eligibility/heading from smooth.cpp/.h and associated pure policy helpers. Compare against current GPU visual resolver, do not replace entire files.
- Detached movement state; non-consuming input peek; no RNG, collision side effects, weapons, audio, events or changes to network tick assignment.
- Bound forecast to at most one original tick, align camera and ship, shortest heading interpolation; reset on discontinuity/restart/focus or ineligible mode.
- Preserve interpolation as fallback. Initially restrict to supported local single-player motion; disable prediction for demos/network/pause/menu and unsupported devices/modes.
- Enable ordinary opt-in presentation mode only after coherent integration, not just validated_prediction flag flip.
- Done: normal play with movement and turning, no camera/ship disagreement, no changes to authoritative replay. Use existing trace only if useful.

### 7. Integrate existing GPU performance features (P1)
Goal: practical native GPU throughput without expanding scope.
- Retain packed atlas, ordered batching/instancing, texture cache and bounded scratch copies already implemented. Keep generation invalidation and pinning; no reordering destination-dependent LUT/shadow/copy.
- Verify existing optimization switches in ordinary missions, then choose conservative defaults based on real performance. Compare 1080p/4K if available, CPU vs GPU, frame time and draw submissions.
- Import CPU frame timing only where missing and immediately useful. No new benchmark framework; optimize only measured bottleneck.
- Done: working atlas/batch path with visually correct output and measured benefit or an explicit reason to leave it optional.

### 8. Finish desktop/web product integration (P1)
Goal: coherent settings and usable builds on desktop and browser.
- Reconcile renderer, smooth/presentation, zoom, fullscreen and widescreen settings with existing startup config. Document exact supported flags and combinations; no aliases unless necessary.
- Preserve one JSPI/Asyncify wait path; inspect browser context restoration and restart behavior using existing diagnostics. No CPU-only Pages workflow imports or deployment.
- Keep legacy CPU default until explicit release choice; strict GPU opt-in fails clearly when unsupported. Node stays CPU.
- Done: representative desktop and available browser mission, settings persist where supported, lifecycle and input work. Record unsupported/unavailable platforms honestly.

### 9. Consolidate and finish (P1)
Goal: a maintainable integration ready for review.
- Remove superseded duplicate helpers or experimental paths only when no caller needs them. Keep legacy CPU/headless, strict parity/reference mode if useful, and independent CPU collision/work surfaces.
- Review outstanding donor changes by semantic category; mark each reused/already present/rejected/deferred with reason. No need to replay historical commits.
- Update user-facing configuration docs and concise current status. Existing full regression suite at the final milestone; preserve original goldens, demos and network behavior. No merge to main without explicit instruction.
- Done: all required features usable, known limitations listed, no unintentional changes to simulation or default/deployment policy.

### 10. Native CPU backend (P2, approved scope)
Deliver Native CPU physical rendering as a selectable advanced mode, approved by the user for academic study, comparative benchmarking and a reference for GPU rasterization. Reuse donor code and the shared Game/Smooth/Viewport and ff_render command contract. Parameterize existing gameplay and parity scenarios across backends; add backend-specific fixtures only where necessary. Compare indexed/RGBA output where exact parity is defined and measure performance under matched conditions. Independent G implementation and isolated opt-in testing may start before A–F acceptance when actual prerequisites exist. All A–F criteria remain required before final integrated approval; final consolidation H follows G. Legacy CPU remains the default. RGB reconstruction/filters and further shader/cache optimization remain optional and demand-driven.

## 4. Detailed donor extraction map
- Shared FLC/RLE: donor 9257497, 29c0025, 6b874ae/f8d71cf, 98fcb85. GPU already has bounded FLC and ordered metadata; inspect before touching.
- Geometry: donor a59b989, e976b26, c3015dd, 4156d4a. Shared viewport/phase already ported to GPU. CPU fractional rasterization and ordered copy are behavioral reference only.
- Restart: donor 3557928/56b0f7e, 5e78b45, a62716b. GPU already integrated counterparts; verify missing lifecycle semantics, do not replace GPU ownership.
- Weather: donor e3d9653/0734e64/86868ec/84b3b21. Compare with existing GPU rain/snow and zoom coverage.
- Zoom: donor cadadd73, 0274b74/553943c, fb478d4/d910987, 7450c80, 8a93e24/34357ef/f5bf775, d6c3756/e9c88fd, 091f8fe/9804580. GPU has analogous implementation; finish actual selectable feature rather than re-porting all patches.
- Prediction: donor f1b3a9c/3d60117, 91d54c5, 3b684ee, 8ce12c9, 2edd068. Main missing coherent feature; inspect live donor files and policy helpers.
- Timing: donor be267f2 and frame_trace.py. GPU already has frame trace tooling in part. Import actual missing producer only if needed.
- Context loss: donor dc35585/023c189/0672425; GPU owns scene and must reconstruct, not copy donor CPU pixel recovery.
- Reference documents: [CPU plan](https://github.com/mrazmichal/firefight-smooth-mod/blob/6396392a4a5d0bf94e277a3ca3b03ee8bca44113/docs/cpu-integration-plan.md), [GPU plan](https://github.com/mrazmichal/firefight-smooth-mod/blob/008422136feddc431ebc875fa78b66f5270eb1f9/docs/gpu-integration-plan.md). Historical references, not competing task queues.

## 5. Work protocol for agents and humans

Follow AGENTS.md and implementation_plan.md. Reuse existing code and implement coherent vertical slices. Keep verification risk-based: focused existing checks when useful, batch at feature boundaries, full matrix at final consolidation. No mandatory test or CI run per row, duplicate manual dispatch, passive CI waits, or speculative testing infrastructure. Review failed tests against the actual game contract; preserve coverage and distinguish code regressions from faulty tests and infrastructure. Pending verification may overlap safe independent implementation; acceptance still requires evidence. Record current status, run SHA/results and blockers only in the live checklist.

## 6. Current checkpoint

See [implementation_plan.md](../implementation_plan.md) for live counts, next actionable ID and per-step evidence. Milestone acceptance is derived from that ledger, not tracked separately here. CPU native/prediction gates and GPU replay-only zoom are not proof of ordinary usable features.
