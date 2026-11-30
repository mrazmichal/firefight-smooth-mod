# Phase 1 — Selective CPU/GPU code integration (ExecPlan)

Status: proposed, not started. Purpose: converge the two codebases into one coherent GPU-first implementation, preserving useful CPU capabilities and setting up subsequent feature completion. This is a production-code integration phase, not a broad validation campaign or a complete release. Read [SYSTEMS.md](SYSTEMS.md) and [ARCHITECTURE.md](ARCHITECTURE.md). Source revisions are pinned in [README.md](README.md).

## 1. Scope and completion
Deliver: one canonical render command/geometry model, GPU native backend retained, legacy CPU intact, common presentation/lifecycle semantics integrated, CPU live input and prediction code integrated as a coherent gated capability, donor zoom/environment differences deliberately reconciled. Existing feature gates may remain where a later phase owns ordinary activation; never label a gated feature done. No wholesale native CPU backend, competing frame guard, renderer disable, CPU-only Pages workflow or mass fixture import. No changes to original simulation, default renderer, main or deployment.

At end, every differing production file group has an explicit disposition and rationale; no unresolved merge conflicts or duplicate ownership paths; build available target; representative CPU/GPU smoke if environment supports; integration and CI states separate. Record actual unverified conditions. Full feature activation and final regression matrix belong later.

## 2. Baseline and three-way analysis
Run from repo root in an environment with Git and donor refs:
```sh
git status --short
git branch --show-current
git merge-base 6396392a4a5d0bf94e277a3ca3b03ee8bca44113 008422136feddc431ebc875fa78b66f5270eb1f9
git diff --name-status 008422136feddc431ebc875fa78b66f5270eb1f9 6396392a4a5d0bf94e277a3ca3b03ee8bca44113
git diff df3491aa78289d7e94566373f70f447635e88ffe 6396392a4a5d0bf94e277a3ca3b03ee8bca44113 -- source/game/smooth.cpp
git diff df3491aa78289d7e94566373f70f447635e88ffe 008422136feddc431ebc875fa78b66f5270eb1f9 -- source/game/smooth.cpp
```
Check branch is cpuGpuIntegrationMerge and baseline production tree matches GPU. Work from actual current target, not overwriting later edits. If pinned objects absent fetch them. Compare both side changes from common ancestor; direct tip diff alone conflates donor additions and recipient improvements. Do not run git merge or use git checkout donor -- entire overlapping file. Transplant semantically complete hunks. Mark identical blobs ALREADY and skip.

## 3. File disposition map
All paths relative to repository; G=source/game/, R=source/engine/1sp/, I=source/engine/1ee/. This map covers every differing production path observed by full recursive tree comparison. KEEP means keep recipient as authority, not ignore donor corrections. ADAPT means compare hunks and import only semantic gaps. Decisions based on direct source excerpts where stated, otherwise provisional until local diff. No blanket file overwrite.

| Group | Differing production files | Decision / why |
|---|---|---|
| M01 geometry | R 1sp_viewport.h,1sp_visual_phase.h,1sp_gpu_geometry.h; GPU-only 1sp_gpu_terrain_math.h; I 1ee_mouse_geometry.h | KEEP GPU fixed terrain residual/project_translation; donor shared helpers already present in inspected headers; ADAPT only missing math |
| M02 command contract | R 1sp.h,1sp_render.h,1sp_scr1.cpp,1sp_scr2.cpp | KEEP GPU exact fields/scoped ownership; donor nativeCpuOwns/fractional residual not replacement; ADAPT proven operation semantics |
| M03 GPU backend | R 1sp_gpu_backend.h,1sp_gpu_cache.h,1sp_gpu_effects.h,1sp_gl.cpp/.h; GPU-only 1sp_gpu_atlas.h,1sp_gpu_batch.h,1sp_renderer_config.h | KEEP GPU authority/projection/cache/atlas/batch; discard donor GPU disabling; inspect portable fixes |
| M04 video | R 1sp_vdrv.cpp,1sp_vide.cpp/.h | KEEP native target, expanded-world/HUD scope, present and context generation; no CPU begin_native_frame/end_native_frame/restore_legacy_frame replacement |
| M05 native CPU | donor-only R 1sp_native_cpu.h | DEFER; use as behavioral reference for raster geometry; do not import new backend in phase 1 |
| M06 input | I 1ee.h,1ee_kbrd.cpp,1ee_mous.cpp,1ee_virt.cpp | PORT live_scan/live_xy/live_is and declarations; retain GPU pointer geometry and event queues; controller prediction unsupported initially |
| M07 frame/prediction | G smooth.cpp/.h,my.cpp/.h,game.cpp | ADAPT forecast and visual heading; KEEP GPU fixed residual, midpoint replay path, tick separation; no donor CPU native frame guard |
| M08 world | G world.cpp/.h,view.cpp/.h; R 1sp_lev.cpp | KEEP expanded read-only gather, exact origin, GPU HUD split; ADAPT missing read-only bounds/restart fixes |
| M09 environment | G neutral.cpp/.h,gman.cpp,myweap.cpp | ADAPT donor weather/anchor/restart semantics; KEEP GPU native rectangles, snow/night/aim/expanded bounds; compare actual hunks |
| M10 platform | G main.cpp; source/compat/browser.cpp/.h; source/engine/1ss/1ss.cpp/.h; web/pre.js; source/CMakeLists.txt | ADAPT only independently useful focus/pacing/audio/build fixes; keep GPU startup/config and web recovery; inspect before action |
| M11 workflows/tests | .github/workflows/ci.yml,gpu-diagnostics.yml,gpu-parity.yml,pages.yml; CPU-only cpu-browser-diagnostics.yml,cpu-renderer-fixtures.yml; GPU-only gpu-browser-restart.yml,gpu-standalone-fixtures.yml,gpu-zoom.yml; tests/check_gpu_demo.cmake,check_simulation_trace.cmake,gpu_cache_test.cpp,gpu_geometry_test.cpp,gpu_gl_test.cpp,render_surface_test.cpp,renderer_smoke.py,renderer_smoke_test.py,check_gpu_native.cmake,check_gpu_simulation_cadence.cmake,check_gpu_zoom.cmake,gpu_optimization_test.cpp,renderer_config_test.cpp | KEEP GPU suite/deployment; donor checks only if essential to existing smoke; do not mass import; compare CI concurrency |
| M12 docs | AGENTS.md,docs/README.md,docs/cpu-integration-plan.md,docs/gpu-integration-plan.md,docs/cpu-gpu-integration-merge-plan.md | consolidate later; planning only now |
| ALREADY examples | R 1sp_render.cpp,1sp_flic_decode.h,1sp_gpu_rle.h,1sp_flic.cpp/.h; G kbdsta.cpp/.h; I 1ee_joys.cpp | identical blob hashes; no transplant |

## 4. Ordered implementation slices

### 1A — Establish recipient contract and actual delta (S01/S04/S15)
Read target + pinned donor/ancestor diffs for M01–M12. Use existing build preset and baseline config. Verify no unrelated changes. Establish short disposition checklist (one row/group) with remaining semantic gaps. This is a bounded first pass, not another exhaustive research project: begin production integration immediately after relevant differences are understood.
Output: exact base and working tree, selected changes, build command; no wholesale merge.

### 1B — Shared geometry, commands and GPU ownership (M01–M05)
1. Compare viewport/phase headers; do not replace GPU project_translation or terrain_origin_fixed. Preserve 16.16 residual and legacy clipping/rounding.
2. Compare command fields and Screen emitters. GPU uses fine_exact, set_fine_exact and init_visual_pixels; donor uses fractional_fine and nativeCpuOwns. Keep existing GPU names/contracts, adapt only missing operation semantics. Maintain CPU collision buffers and CPU fallback.
3. Preserve NativeCommandBackend, GpuBackend, SurfaceStorage authority/generation, indexed LUT ordering, alias/copy semantics. Do not bring donor CPU-native frame begin/end or restore_legacy_frame into GPU.
4. Keep GPU atlas/batch/config and native target binding. If no donor gap, mark group already satisfied and move on.
Outcome: one canonical command and geometry path, no new rendering abstraction. No new geometry tests unless reproducing concrete failure.

### 1C — Input and frame state convergence (M06, M07)
1. Add donor Kbd::live_scan, Mouse::live_xy, Vkey::live_is declarations and implementations together. Compare CPU live pointer conversion against GPU 1ee_mouse_geometry.h; derive from current coherent mapping without consuming queued input, changing wire pack, or replacing GPU remap. Preserve joystick tick behavior; no new controller prediction.
2. Keep Game::main_loop, simulation_step, render_frame and replay midpoint behavior. Do not import NativeFrameGuard or CPU restore_legacy_frame. Preserve checksum-before-activation and Smooth::tick_done ordering.
3. Reconcile Smooth state reset and visual fraction semantics without replacing exact GPU plane residual. Port only useful missing timing producer if needed; no new diagnostics.
Outcome: input API and snapshot lifecycle available to prediction while normal tick behavior remains unchanged. This slice can proceed while 1B CI runs if the public contract is settled.

### 1D — Transfer active prediction as coherent feature code (M06/M07)
1. Import detached VisualMotion + Myship::predict_visual and declaration (CPU my.cpp:1120–1190). Reuse movement operations on value copies only; never instantiate/run gameplay object. Keep existing local ship/mode/alive/shake/device restrictions.
2. Port donor Smooth forecast state, eligibility, bounded fraction, camera/ship joint resolution and discontinuity handling. Reuse existing GPU PredictionEligibility helper; do not duplicate. Adapt forecast to GPU exact visual_position and prepared_plane_exact paths.
3. Add visual_phase/ship_phase and update all relevant visual-only ship draws (main sprite, borders, effects, exhaust, shadow) consistently; do not alter authoritative get_phase or weapon timing. Keep CPU legacy behavior when prediction off.
4. Reset forecast on mission/restart/focus/pause/menu/unsupported input and snapshot discontinuities. No RNG, collisions, audio, fire or network side effects.
5. Keep existing safety gate until feature activation phase, with explicit status 'integrated/gated'. If normal opt-in can safely be completed in same coherent slice, do so only if all eligibility and presentation integration is satisfied; otherwise do not claim feature done. No fake validation switch.
Outcome: missing donor production capability integrated without coupling to native CPU backend. Prediction activation/completeness remains separate from integration. Existing demo smoke is sufficient for simulation-adjacent regression check at this point.

### 1E — World, environment, HUD and aiming convergence (M08/M09/M04)
1. Compare World::display, Level gather, View::run_hud and Game::display_service. Preserve GPU read-only look_at and stock activation in simulation_step. Keep expanded scope and exact residual; no second zoom implementation.
2. Compare donor wrap/anchor semantics for background/fog/cloud/rain/snow and night mask. Keep GPU fractional rectangle/terrain paths. Import only missing coverage or lifecycle logic. No new weather system.
3. Keep GPU centered HUD projection and stock menu/fade order; align donor ship HUD classification only where behavior differs.
4. Preserve GPU native_world_input and pointer remap across layout/zoom changes; ensure new live_xy uses same logical mapping. No expanded authoritative input protocol.
5. Leave zoom gate false if still incomplete; document exact remaining world/HUD/input gaps for subsequent activation phase. No artificial replay-only feature claim.
Outcome: one shared world presentation model, no redundant CPU native world pass.

### 1F — Lifecycle, platform and build integration (M09/M10)
1. Compare Update::release (legacy spelling realase), GameManager restart, View cleanup and Smooth reset. Invalidate before borrowed pointers die, rebind camera after new objects. Preserve GPU present serial and context generation.
2. Inspect browser.cpp/.h, pre.js, main.cpp and audio diffs individually; adopt only relevant portable behavior. Keep JSPI/Asyncify pacing single-owner and Node/headless CPU. Do not replace GPU browser loop with donor CPU-only recovery.
3. Update source/CMakeLists only for necessary production additions. Keep GPU build/test registration and workflows; do not deploy.
Outcome: unified code builds without lost GPU lifecycle/platform behavior. Platform checks may run asynchronously.

### 1G — Consolidate phase and handoff
Review all M01–M12 dispositions. Remove superseded code only if actually introduced/unused and no caller relies on it. Check diff against GPU recipient for accidental reversal of GPU features. Confirm build on available preset (e.g. cmake --preset linux-gcc then cmake --build --preset linux-gcc-release if dependencies exist). Run existing representative smoke/demo and strict GPU mission if supported, report exact limitation if not. No new suite. Record gate states and feature-specific remaining work by system ID; subsequent roadmap will finish native GPU, smooth, zoom, prediction and optimization.
Outcome: merge-ready integrated code, not necessarily completed product.

## 5. Dependency and CI policy
| Slice | Hard prerequisite | May overlap CI of |
|---|---|---|
| 1B | 1A | baseline |
| 1C | 1A, stable geometry interface | 1B |
| 1D | live API and snapshot contract in 1C | 1C |
| 1E | stable geometry/commands 1B, input mapping contract 1C | 1D |
| 1F | affected ownership contracts 1B; lifecycle changes in 1C/1E as applicable | 1D/1E |
| 1G | integrated slices | ongoing nonblocking CI |

Implementation first: compile locally when practical; submit coherent change sets; CI runs on fixed revisions. Check completed results at natural boundaries. Keep one meaningful checkpoint run from cancellation; inspect existing concurrency before changing it, avoid workflow redesign. Do not wait idle. If red indicates a broken prerequisite (compile/link, authoritative replay divergence, invalid ownership or ordinary launch failure), fix before dependent work; otherwise continue next independent slice and record issue. No masking failures, changing goldens to pass, or claiming unrun tests. Existing complete regression suite at later final checkpoint.

## 6. Progress (initialize at execution)
| Slice | Implementation | Validation | Evidence / blocker |
|---|---|---|---|
| 1A | TODO | not run | |
| 1B | TODO | not run | |
| 1C | TODO | not run | |
| 1D | TODO | not run | |
| 1E | TODO | not run | |
| 1F | TODO | not run | |
| 1G | TODO | not run | |

Record concise actual change, commit, CI link/status and remaining blocker. Update at coherent milestone boundaries, not every micro-commit. Agent can proceed to next dependency-safe slice while CI runs. No production work initiated during creation of this document.
