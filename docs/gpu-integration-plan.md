# GPU integration — single active implementation plan

Target: `gpuConversionIntegration`. Consolidated 2026-11-29 from the original GPU plan, source audit, individual reports and presentation proposals. Status: **not acceptance-ready**. This is the authoritative task order and status for agents; historical documents are evidence, not additional task lists. Start with [agent instructions](../AGENTS.md) and [repository rules](../CLAUDE.md). Use [documentation index](README.md) for reference material.

## Goal and non-negotiable invariants

Render the complete original Fire Fight scene at native drawable resolution using original crisp pixel-art texels, with fractional sprite/camera/terrain motion beyond the artwork grid. Hardware acceleration is a means, not the goal. Preserve legacy exact indexed parity independently of native smooth sampling. No replacement art, generic blur or global framebuffer shift masquerading as per-layer motion.

Original v1.1 simulation remains authoritative: 33 ms ticks, physics, AI, collisions, RNG, builder activation, input/event order, demos, checksums and multiplayer protocol. Rendering/prediction/zoom may not mutate gameplay or change which input is assigned to a tick. CPU remains default; Node/headless CPU. GL 3.3 / GLES 3.0 / WebGL 2. No silent fallback in strict GPU mode. No recurring whole CPU framebuffer upload/readback in GPU gameplay (explicit capture, changed dynamic assets and safe transitions are exceptions). Do not change goldens to hide regressions. No merge into main or modification of source branches without explicit direction.

## Current integration checkpoint — CPU sibling audit (2026-11-30)

Pinned donor: [cpuIntegration @ 7bc2d64](https://github.com/mrazmichal/firefight-smooth-mod/tree/7bc2d64d79754b626705bddf34f34a253b50042b), recipient 17e498f, common ancestor df3491aa78289d7e94566373f70f447635e88ffe. GitHub comparison reports 155 donor-only and 93 recipient-only commits. Reviewed all donor commit subjects, changed-path inventory, [CPU plan at pinned tip](https://github.com/mrazmichal/firefight-smooth-mod/blob/7bc2d64d79754b626705bddf34f34a253b50042b/docs/cpu-integration-plan.md), and selected live implementation gates. This is a source inventory and selective code audit, not a complete conflict resolution or runtime verification.

**Source precedence:** use the CPU sibling as primary donor for shared presentation, prediction, zoom, lifecycle and test improvements; older R5/R6/prediction/zoom branches are provenance and fallback references only. Keep GPU branch's authoritative persistent indexed scene, native GPU adapter, strict ownership, atlas/batch/cache and transfer constraints. Do not merge/rebase the CPU branch wholesale: it explicitly disables GPU rasterization and has incompatible CPU-specific command projection and presentation ownership. No change to cpuIntegration, main, Pages deployment or source branches.

### Donor refresh and P0-1 implementation (2026-11-30)

Latest CPU tip at inspection: [6396392](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113), five commits after 7bc2d64. Use this newer pin for all subsequent shared extraction and recheck tip before each patch. b5ed5a7 adds explicit Emscripten html5_webgl.h for callback API; incorporate when adapting GPU context callbacks (P0-5), not unused includes. a0fe0eb/d531590 preserve fractional zoom input edges through HiDPI conversion and reject out-of-drawable viewports; use the corrected 1sp_viewport.h and independent odd/fractional/invalid fixture expectations for shared projection and zoom (P0-3/P1-8), not the older rounded implementation. 7f0723d/6396392 record evidence. CPU donor FLC header/test are unchanged and donor documents GCC/Clang ASan/UBSan success, not full engine validation.

P0-1: 1sp_lreb.cpp is already byte-identical to donor; retain it. Extract bounded FLC decoder, production wrapper, palette scratch capacity guard and packet fixture from current donor; port optional ordered RLE run metadata and boundary/atomic failure fixture without changing default pixel output or losing existing GPU RLE tests. Register flic_decode in CTest and synthetic GPU parity workflow. Existing GPU-specific code, frame transfer policy and goldens unchanged. Recipient CI 46324226598 and parity 46324226612 pending at inspection; current engine build unverified. No new prediction/zoom activation. Next P0-2: obtain actual build evidence and correct errors; port independent sanitizer/cadence fixtures.

P0-2 standalone gate: donor tip rechecked, unchanged at 6396392. Import donor frame_trace.py and frame_trace_test.py verbatim (analysis consumer only; actual FRAMETRACE producer remains P1-6). Add independent GPU standalone GCC/Clang ASan/UBSan workflow covering existing branch-specific surface, geometry, RLE, cache, optimization, renderer configuration and FLC fixtures without SDL/GL or full dependency build; no concurrency cancellation policy. Keep GPU-specific fixtures, do not replace with incompatible NativeCpuTarget tests. CI 46324757826 and parity 46324757839 pending on c53db1c, prior runs cancelled. New workflow has not executed; no current engine or sanitizer acceptance. Next reconcile cadence trace producer and investigate actual CI results before enabling features.

P0-2 cadence follow-up: current donor unchanged at 6396392; port diagnostic irregular batch suppression and selected scalar state hash after activation from donor 5d970af/f1998b7, retain FF_SYNC, separate stdout STATETRACE and preserve no-step replay probe. Register original level1 and golden green3 headless 1/2/3/10/0/-1 matrix; strict GPU demo/atlas/batch comparisons also require equal contiguous scalar state traces. This is not a complete state hash or timed FPS acceptance. CI 46324860604/parity 46324860653 pending, independent fixture 46324860617 in progress on 6b453c6; new tests not executed.

P0-3 shared geometry first slice: donor rechecked unchanged at 6396392. Import exact backend-neutral 1sp_viewport.h and 1sp_visual_phase.h; SDL layout now delegates to shared picture_viewport for both CPU and GPU (native acquisition already uses layout). Extend existing GPU geometry fixture with donor phase/clip/wrap/viewport/adjacent-edge and latest fractional HiDPI input tests a0fe0eb/d531590. No live zoom input or prediction activation, no changes to native command projection or Smooth phase dispatch yet. Verified previous standalone sanitizer workflows succeeded on 6b453c6 (46324860617) and f2a28fa (46324992866); full CI 46324992820 and parity 46324992856 pending on f2a28fa. New geometry patch unexecuted. Next reconcile native command projection and shared phase callsites against CPU oracle.

P0-3 phase consolidation: donor tip rechecked unchanged at 6396392; previous geometry/sanitizer run 46325220950 succeeded on 87c2714. Replace duplicate R6 terrain math with compatibility aliases to shared visual_phase; extract exact native gather-origin fixed residual into shared helper and use it in Smooth::begin_frame. Preserve truncation of camera before subtraction (not CPU residual rounding), original gather origin and legacy integer phase. Fixture compares against former formula over signed coordinates, scales and fractional plane multipliers and verifies alias identity. No changes to object positions, scheduling, native command projection or activation. Full CI 46325220890/parity 46325220838 still pending; this patch not executed. Next reconcile physical command edge projection and ordered copy/shadow against CPU oracle.

P0-3 shared native command edges: donor tip unchanged at 6396392. Adapt GPU legacy-command projection for sprite/glyph and independent-source copy to shared fixed-point project_quad; both edges are projected once, preserving adjacency rather than independently rounding origin and extent. Bound input to the donor's native dimension/coordinate contract. Retain existing scissor, ordered same-root copy and shadow displacement rounding (CPU uses symmetric nearest for shadow, GPU uses increasing-coordinate half tie; must resolve with independent ordered oracle before changing). Add rational edge/adjacency fixture across signed origins and odd scales. Previous standalone run 46325385701 still in progress; CI/parity 46325385753/46325385738 pending on 7aba957. Current patch not built or run. Rectangle/scissor and dependent copy comparison remains open.

P0-3 rectangle/clip slice: current CPU pin unchanged at 6396392. Previous standalone ASan/UBSan run 46325499196 succeeded on 728004c, full CI/parity pending (46325499169/46325499275). Introduce shared clamped fixed_pixel_edge (half-open pixel center coverage) and use projected fixed edges for canonical native clear/rectangle/effect and sprite/glyph/independent-source clip. Validate bounded quad once before projecting clips. Keep direct world-space helper and dependent sampled/copy paths unchanged until their separate ordered oracle; preserve legacy parity path. Add independent pixel-center count fixture for half ties, adjacent LSBs and extreme clamping. Current patch not built/tested; next dependent copy/shadow oracle and weather integration.

### Reuse map and revised execution order

| Order / original phase | Donor implementation and provenance | Recipient action / acceptance |
|---|---|---|
| P0-1 / 1–2 | Shared packed RLE alignment 9257497; optional ordered run metadata 29c0025; bounded FLC decoder 6b874ae/f8d71cf, caller capacity 98fcb85, tests fd65a2f/e52185a | Audit existing fixes first, port missing bounded decoder and independent fixtures; keep FLC CPU-authoritative, compare unchanged title/sprite/golden demos and sanitizer results. Preserve GPU-specific RLE modes/coverage. |
| P0-2 / 1–6 | CPU fixtures and trace tooling (81612dc, 7d565bc, 5d970af, ceccfca, f1998b7, 1fc8deb), browser diagnostics, frame_trace.py | Repair/compile current GPU head before further feature activation; import independent fixtures and irregular cadence/state tracing, reconcile FF_SYNC vs SIMTRACE/STATETRACE. Keep separate stdout traces; require strict actual GPU activity and transfer budgets. Do not replace GPU CI with CPU-only workflow. |
| P0-3 / 3–4 | 1sp_viewport.h (a59b989), 1sp_visual_phase.h (e976b26), shared fractional geometry and CPU pixel-center raster oracle (c3015dd, 4156d4a, 218ba53, 41e9e56), weather interpolation and wrap (e3d9653, 0734e64, 86868ec, 84b3b21) | Reconcile existing RenderViewport/project_native_legacy_command with donor fixed-point rules; one shared world/physical layout, no double scale/residual. Port tests as independent CPU oracle for GL/GLES, including ordered shadow/copy, nested point samples, odd sizes and seams. Review Smooth/Screen/neutral/world paths, do not replace native GPU with NativeCpuTarget or upload its entire output. |
| P0-4 / 5 | Restart invalidation and camera rebinding 3557928/56b0f7e; actual gameplay submission marker 5e78b45; death/restart harness a62716b/30926ff/0386607; checked presentation and stale snapshot fixes a4ecf8c/93d01e8/0a6ccef/06056ce | Port common View/Smooth invalidation and local player rebinding, verify native GPU scopes and persistent framebuffer across fade/restart/menu/mode changes. Adapt test markers to actual strict GPU submission; CPU snapshot restoration is not a GPU ownership model. No recurring full-frame readback/upload. |
| P0-5 / 5 | WebGL recovery dc35585/023c189/0672425, forced-loss browser fixture 0a4fe5f/e232ade | Reuse browser context detection and forced-loss test, preserve single browser wait. CPU recovery can re-upload authoritative CPU pixels; GPU must invalidate scene/cache/queued resources and reconstruct from full render at safe boundary (including palette/LUT/assets), or fail explicitly. Never treat stale CPU bytes as authority. |
| P1-6 / 6 | Timing telemetry be267f2, frame_trace.py and browser diagnostics cc49a1a/2fa3095 | Retain GPU atlas/batch/perf counters and four-way optimization replay; add frame/tick/render/present timings, native matrix and comparable browser/hardware data. No timing rewrite or new rAF loop. |
| P1-7 / 7 | Detached forecast/live input f1b3a9c/3d60117, bounded policy 91d54c5, Smooth integration 3b684ee, heading 8ce12c9, endpoint telemetry 2edd068 | Port shared game/input/Smooth logic by semantic diff, keep original tick assignment and existing GPU position provider. Preserve compile-time validation gate initially. Enable only after independent policy fixtures and actual local gameplay tests show no mutation/RNG/input consumption, coherent ship/camera and bounded error. |
| P1-8 / 8 | Zoom geometry cadadd73, read-only gather 0274b74/553943c, world/HUD scope fb478d4/d910987, sprite/rect expansion 7450c80, fog/lightning/night/weather 8a93e24/34357ef/f5bf775, input mapping d6c3756/e9c88fd, centered zoom HUD 091f8fe/9804580 | Port shared gather, projection, aim mapping, HUD traversal and environmental coverage; implement GPU world/HUD scope in existing NativeCommandBackend. Keep target physical size; 150% expands 320x200 to 480x300. HUD scales 100/zoom, centered, not double-scaled; overlays remain stock. Preserve read-only gather and document dormant object pop-in. Native zoom stays gated until tests pass. |
| P2 / 9; P0/P1 / 10 | CPU standalone sanitizer and JSPI/Asyncify diagnostic infrastructure | Optional RGB reconstruction only after core acceptance; final cross-platform goldens, network, strict GPU and hardware benchmarks remain required. |

### Current evidence and gates

- Donor code still explicitly declares validated_prediction=false in smooth.cpp and validated_native_mission=false / validated_zoom=false in 1sp_vdrv.cpp. Thus prediction/native CPU/zoom are implemented candidates, not accepted runtime features. Do not open gates simply because donor has code.
- Donor standalone Native CPU renderer fixtures succeeded on 9dd279c (46324258352) and fec68d1 (46324240937); 06056ce fixture 46324327829 in progress, latest 7bc2d64 fixture 46324346016 queued. CPU plan records local GCC/Clang ASan/UBSan bounded FLC fixture success with exact source/test blobs; not full original asset or game acceptance. Full CI/browser diagnostics at 06056ce pending; no full CPU runtime acceptance inferred.
- Recipient strict full legacy parity historically passed on 732e8f1 (46312076909); subsequent native/atlas/batch work is not accepted on current head. Workflow syntax failure at 6699a88 (46324114097) repaired in 17e498f; obtain actual current build and test outcomes before continuing production features. Many intervening jobs were cancelled. Fix compile/fixture issues first; no more unverified production feature stacking.
- Immediate next patch: inspect current CI jobs and reconcile shared FLC/RLE correctness with donor, then port independent geometry/cadence fixtures. Follow with common lifecycle and shared projection extraction; prediction and zoom use pinned CPU donor rather than restarting from old prototypes. Keep per-patch tests and evidence in this plan.
- User-visible goals from CPU plan also apply: rain/snow coverage of both widescreen strips and zoom margins, black-screen death/restart regression, centered HUD following world zoom; treat as acceptance items, not confirmed fixes. Maintain existing independent display FPS and 33 ms simulation; historical browser rAF regressions in CPU plan are guardrails, not changes to import.

## Historical implementation checkpoints (source baseline 291be2f)

| Area | State / next action |
|---|---|
| R1/R2 | Prototype and canonical ff_render API imported; integrated build/GL parity not established. |
| R3 | Stable shared asset IDs, bounded definitions and cache imported; tryGpuSprite is a temporary opt-in per-sprite upload/readback (2c0adc9), not a persistent backend. Replace it. |
| R4 | GL primitive/effect/shcopy helpers imported; 291be2f adds opaque overlapping row memmove and regression fixture. Screen dispatch, views and ownership remain incomplete. |
| R5–R9 | Useful source implementations available; not integrated as production features. |
| R10 | Verification/benchmark scripts imported; actual GPU trace/capture provider missing. |
| CI | 2c0adc9 failed; c031703 fixes Cmd_line include/log format, 1065689 fixes MSVC math guard. Subsequent runs cancelled or in progress at audit; recheck latest Actions before work. No integrated passing gate claimed. |

Gate A implementation checkpoint after cac1dd8: added a strict single-visual-root GpuBackend pass for clear, rectangle, LUT effect and same-root copies, with nested views and explicit capture. Mixed-command fixture compares odd-width GPU output to a padded CPU oracle and checks fail-closed invalidation. CI/local execution not yet verified; sprites, overlapping snapshot copies, synchronized roots, context lifecycle and gameplay dispatch remain pending.

Gate A follow-up after 198a3ab: canonical pass now draws cached hires sprite commands (modes 0/1/2/3/5/6, scale and vertical mirror, root clipping) and implements overlapping snapshot copies separately from legacy row copies. Extended mixed fixture with the real scaled walker and non-commutative LUTs. CI 46291886865 was still in progress at inspection; this follow-up is not locally executed. Nested sprite clipping, shcopy command dispatch, synchronized roots, context lifecycle and gameplay routing remain pending.

Gate A follow-up after cb80bef: added root-relative GL scissor for nested sprite clips and canonical mode-4 shadow-copy dispatch with explicit signed root byte offset. The latter rejects padded roots and non-root sources rather than silently changing address semantics. Extended strict fixtures for scaled clipped sprites and ordered shadow copies against the original walker. CI 46292174912 was in progress; previous runs were cancelled, no passing gate claimed. Synchronized ownership, context lifecycle and gameplay routing remain pending.

Gate A follow-up after a6dea5b: synchronized roots now support explicit CPU seed and end-readback with stride padding retained; CPU access while GPU-authoritative is rejected. Scene generation changes on target destruction/GL teardown and an active pass detects stale generations before dispatch, invalidates views, and refuses stale CPU reseeding. Added strict ownership fixture including scene destruction and explicit recovery. This is not browser context-loss recovery or multi-root persistence; gameplay routing and hardware/CI acceptance remain pending. CI 46293454120 was in progress; earlier runs cancelled.

Gate A/B prerequisite after 5235edb: canonical copy now accepts independent CPU-authoritative source views, uploads only the requested strided region as a temporary indexed texture, and preserves keyed/snapshot/legacy semantics for independent roots. Added a CPU/GPU fixture with nested views, padding, key zero and source mutation between copies. Gameplay Screen dispatch remains CPU; no claim of transfer-free gameplay or CI parity. CI 46294400214 was still in progress; earlier runs cancelled. The next gameplay routing work must audit raw CPU borrows, font/FLC and screen lifetimes before enabling a strict visual pass.

Gate B routing prerequisite after a1b0872: added a scoped backend binding for one explicitly GPU-authoritative visual root and routed Screen sprite, clear, rectangle, effect, copy and bound pixel plots through canonical dispatch. Removed the unnecessary early CPU write borrow in typed sprite dispatch; collision and pointer-offset shadow paths still use the legacy walker. CPU-only roots remain independent and GPU dispatch never falls back. Added backend-independent routing tests. No gameplay caller binds a visual root yet; fonts, pointer-offset shadows, frame presentation and capture still need migration. CI 46294528459 was queued at inspection; previous runs cancelled. No passing gate claimed.

Gate B/D prerequisite after ede8ba2: bound Screen text emits canonical glyph coverage commands from the original compiled font rasterizer, with zero-valued ink, scale, reverse row order and nested destination support. CPU text path remains unchanged. Added GPU/legacy walker fixture with accented byte glyphs and padded roots. Glyph textures are temporary, not cached; gameplay frame binding, shadow routing and capture remain pending. CI 46294661003 was pending at inspection and previous runs cancelled; no test execution claimed.

Gate B/D follow-up after 38c6881: explicit backend capture now supports nested GPU views without CPU ownership transition; Screen::capture uses a packed snapshot for both CPU and bound GPU views, zeroes BMP row padding and updates the file size for actual dimensions. Added a strict capture fixture verifying view coordinates, covered zero, independent snapshots and continued GPU writes. Capture is deliberately a diagnostic full-root readback, not a per-frame transfer. Gameplay frame binding, presentation and shadow call-site routing remain pending. CI 46294773705 was in progress; no local execution or passing gate claimed.

Gate B/D follow-up after 35e90c0: explicit bound-root presentation resolves the indexed scene directly to the drawable, then resumes the same GL pass without clearing or framebuffer transfers. VD_sdl chooses this path only for an explicitly bound last_screen; frame dumps capture on demand and clear dispatches to the bound backend. Existing CPU presentation is unchanged. GPU presentation currently uses nearest indexed resolve, not sharp RGB reconstruction; no gameplay caller binds last_screen yet. CI 46294952810 was in progress at inspection; no local runtime validation claimed.

Gate B activation after 2d86612: VD_sdl now exposes opt-in strict gpu_indexed=1, creating one visual root and persistent GpuBackend binding at first screen acquisition and retaining it across release/present. Widescreen side clears use typed commands; video-mode teardown unbinds before destroying GL and invalidates old views. CPU remains default. This is an integration entry point, not acceptance: raw CPU consumers (including FLC and shadow-copy callers) still fail rather than silently fall back. CI 46295078560 was in progress at inspection. No local tests run. Next: exercise real mission/title paths, migrate remaining raw consumers and fix CI before claiming Gate A/B parity.

Gate A/B follow-up after bdb8bf0: added explicit Screen::shadow_copy accepting a source Screen, resolving same-root offsets without CPU pointer borrows in the bound GPU path and retaining the legacy CPU walker. Existing pointer-based callers still need migration; independent GPU shadow sources are rejected. Corrected snapshot copy Y delta for bottom-up GL coordinates and adjusted the overlapping-row fixture to require success. CI 46295397624 was in progress; no local execution claimed.

Gate A/D ownership follow-up after dfe0426: ending an indexed GPU pass now invalidates its root generation and authority; explicit synchronized readback closes the pass with CPU-only authority while preserving valid CPU views and bytes. Removed duplicate teardown invalidation. Extended the capture fixture to reject stale views and reinitialize a fresh generation. CI 46295530193 was still building on all four platforms at inspection; no local execution or passing gate claimed.

Gate A/D strict selection follow-up after 9d4edc3: VD_sdl rejects gpu_indexed=1 with gl=0 or GL initialization failure before SDL fallback, and checks for a GL drawable before allocating the CPU framebuffer. CPU remains default. Source inspection only; no local build or regression execution. Prior CI 46295834210 was still in progress at inspection. Gameplay/FLC migration and strict runtime verification remain pending.

Gate A/B diagnostic isolation follow-up: the scoped binding now exposes whether a persistent scene is active. The legacy gpu_sprite_pass diagnostic is suppressed for all destinations during that binding, including independent CPU-only roots; tryGpuSprite also refuses direct calls during a binding, before any GL operation. Added binding lifetime/independent-root assertions to render_surface. CI 46296923307 was queued at inspection; no local runtime verification. FLC/gameplay migration remains pending.

Gate A/B/D real-title verification follow-up: explicit shot_indices=1 saves packed raw palette indices alongside requested frame dumps; strict capture rejects missing GPU ownership and activation is logged. Optional FF_GPU_GAMEPLAY_TEST registers gpu_title_parity, comparing 10 fixed title frames in CPU+GL vs strict indexed GPU at scale 1, including raw bytes and BMP hashes. No normal-frame transfer added. CI 46297058373 was pending at inspection; this new test is unexecuted and not enabled by default. Mission parity and FLC routing remain pending.

Gate B verification follow-up: optional FF_GPU_GAMEPLAY_TEST now registers gpu_demo_level1_parity. It replays the original level1 demo on CPU+GL and strict indexed GPU, requires completion in sync and explicit GPU activation, compares identical nonempty sparse frame sets (every 60 presented frames), packed indices and BMP hashes. Captures/logs remain for diagnosis. This is a test harness, not evidence of mission rendering success; CI 46297174153 was in progress at inspection. No local build or actual GL execution performed.

Gate A/B/D device ownership follow-up: strict VD_sdl initializes and binds the visual GPU root at video-mode initialization, rather than first screen acquisition. It no longer allocates a redundant CPU framebuffer or legacy upload texture, and present/capture accept the GPU-only device; missing strict scene cannot fall back to an upload. CPU mode unchanged. Statistics backgrounds still copy CPU assets; direct redraw needs frozen pattern phase and clipping audit. CI 46297278463 queued at inspection; no local build or GL execution.

Gate B/D statistics background follow-up: opaque Screen::copy accepts an opt-in CPU source cache hint, used by both statistics background copies. A single scene-local texture retains exact packed index/coverage bytes (up to 8 MiB); equal dimensions/bytes reuse it, mutations replace it, scene destruction releases it, larger sources use the existing temporary upload. No change to CPU rendering, frozen pattern phase or clipping. CPU packing/comparison still occurs; this is not an atlas or general transfer-free gameplay claim. Extended external-copy fixture for repeated and mutated sources. CI 46297458576 in progress at inspection; local build/GL tests not run.

CI integration follow-up: disable cancellation of running CI on gpuConversionIntegration only; GitHub concurrency may still replace pending runs. Linux GCC adds experimental real-game parity under Mesa/Xvfb and retains captures/logs as artifacts. The step is explicitly nonblocking until title/mission parity is proven; established tests remain blocking. Run 46297637484 was in progress before this change. No claim of successful game parity or physical GPU performance.

Gate D performance follow-up: constant coverage rectangles, snapshot/ordered copies and RLE shadow copies now reuse a single immutable 1x1 mask texture per GL scene. Scene destruction frees it; creation failure still fails the command. Existing mixed/ownership/shadow GL fixtures exercise these paths; no new runtime results or benchmark claimed. CI workflow repair 85b4f31 was pending at inspection, earlier daa5323 run still active.

Gate D performance follow-up: dependent palette effects and ordered/snapshot/shadow copies now copy a conservative source rectangle into the existing scratch texture at unchanged GL coordinates. Integer geometry includes a one-texel guard, clips to the scene and applies copy source offsets; fractional geometry retains the full snapshot. Draw order and shaders unchanged. Geometry fixture covers mirror, offset, clipping, offscreen and fractional fallback. Existing GL fixtures remain the parity gate; no runtime or performance result claimed.

Gate D performance follow-up: cache exact LUT contents separately for 256 and 65536 entries and retain a dedicated dummy sampler texture for commands without a LUT. Only changed tables are uploaded; scene destruction releases textures and clears validity. GL mixed fixture now covers repeated LUT, in-place mutation and intervening copy. No build, GL parity or performance result claimed.

Gate A/D lifecycle follow-up: VD_sdl mode teardown unbinds and ends the owning strict backend, then explicitly frees the indexed scene and mode-local mask/LUT/copy textures even when the GL context is retained. Replacement modes receive a new scene generation, including same-size recreation. CPU path unchanged. Existing ownership fixture covers scene destruction and stale views; device-level mode switch and browser context restoration remain unverified. CI 46298264636 pending at inspection; no local build or runtime result.

Gate A ownership follow-up: check active GL scene and GPU authority before acquiring either cleared or seeded backend passes, so a rejected second backend never invalidates the first root or touches its scene. Ownership fixture attempts same-root and independent seeded acquisitions, then verifies original generation, contents and continued rendering. Single render thread contract unchanged. Local build and GL execution not performed.

Gate B/D glyph cache follow-up: compiled glyph coverage textures up to 8x8 are reused by exact dimensions and bytes in a bounded 256-slot scene-local FIFO cache, independent of ink, mirror and scale. Larger glyph commands retain temporary textures; mode teardown frees cached handles. Extended glyph fixture with repeated coverage and changed ink. No local build or GL parity result; CI pending at inspection.

Gate A lifecycle follow-up: cleared and seeded indexed passes share one raster-state setup, including disabling face culling, so winding-dependent mirrored sprites are not affected by inherited GL culling state. Existing mirrored glyph/sprite fixtures exercise both pass types; no new runtime result claimed. CI 46298801962 pending at inspection.

Gate D transfer instrumentation: cumulative counters record attempted legacy full framebuffer uploads, explicit indexed seeds and indexed readbacks with logical pixel totals. GPU-to-GPU copies and asset/LUT transfers are excluded. Capture fixture now asserts three persistent presentations cause no counted transfers and two explicit captures count exactly two full-root reads. This is synthetic instrumentation, not gameplay trace evidence or measured bandwidth; no local runtime execution claimed.

Gate D gameplay transfer gate: opt-in gpu_transfer_stats=1 logs cumulative framebuffer counters at strict video-mode teardown. Title and level1 parity scripts require no legacy uploads or seeds, and exactly one full-root readback per saved explicit capture (640x400). Missing diagnostics fail the test. Asset uploads and GPU-to-GPU copies remain outside these counters. No runtime execution claimed; CI pending at inspection.

Verified CI evidence (daa53230f244bcaa58533e0aa7d03f5e02b718c5, run [46297637484](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46297637484)): Linux GCC Debug 74/74 and Release 74/74 passed; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_gl$' --no-tests=error --output-on-failure` passed 1/1 (2.12 s); renderer_desktop_smoke passed 1/1 (9.65 s). Linux Clang job succeeded. Windows and Node jobs still running at inspection. This predates subsequent renderer changes and the experimental real-game parity CI step. Latest code d2da5a0 run 46299077228 pending; no current-head or mission parity acceptance claimed.

Independent GPU verification workflow: `.github/workflows/gpu-parity.yml` runs Linux GCC Release with strict synthetic GL, desktop smoke and real title/level1 parity tests. It has a distinct concurrency group and preserves logs/captures even on failure; tests are blocking in this workflow. Push trigger restricted to gpuConversionIntegration; existing multiplatform CI remains unchanged. No runtime result claimed.

Independent GPU parity run [46299898062](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46299898062) on 1671474 failed during Release build: tests/gpu_gl_test.cpp:305 conflicting declaration of `after` in capture_commands. Rename the second snapshot to after_captures; no production behavior or expected counters changed. Both runtime test steps were skipped. Rebuild required; no parity acceptance claimed.

Verified independent GPU CI [46300082506](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46300082506) at 75c29c7: Release build succeeded; six synthetic/desktop tests passed; title and level1 real GPU processes aborted while CPU runs passed harness checks. No frame comparison reached. Emit failed process stdout/stderr to CTest console in addition to retained run.log so the next run identifies the actual strict runtime error. No renderer fix or acceptance claimed.

Verified run [46300304489](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46300304489) at 3900b4c: Release and six synthetic/desktop tests passed; title captured all ten frames with legacy=0 seed=0 readback=10 uploaded=0 readpixels=2560000, then aborted at shutdown with corrupted double-linked list. Level1 aborted with CPU surface not authoritative. Immediate priority: instrument the real executable with ASan/UBSan and use GDB catch throw on level1 to identify the exact caller. Independent diagnostic workflow preserves output without weakening strict ownership or parity. No fix claimed yet.

Diagnostic run [46302244898](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46302244898) built the instrumented executable successfully but ASan stopped both paths during startup in RegData::FromRegistry at strcpy(NetGameName,temp), where the registry returns the destination itself as default. UBSan also identified Text::endarea reading areaid[-1] and unaligned packed text counts in convert_texts. Fix exact self-copy for game/player names and bound persisted copies; reorder endarea guard. Packed text alignment remains open; no renderer crash stack obtained yet. Retrigger diagnostic workflow for these source changes. No GPU parity or crash fix claimed.

Startup diagnostic follow-up: replace unaligned int pointer access to packed variable-length text group counts in convert_texts/get_menu_text with memcpy-based loads, initialization and increments. The existing consumer already uses memcpy; byte layout, integer width, count order and parser semantics are retained. Diagnostic run 46302523728 on 175fe8e still in progress at inspection; no runtime verification of this patch yet. Both GPU crashes remain open.

Diagnostic run [46302523728](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46302523728) at 175fe8e advanced past the network name copies, then ASan stopped at RegData::FromRegistry:409 (Players.Names[i] self-copy). Guard the remaining registry default self-copy and bound the persisted profile name to the actual array. No renderer stack yet; follow-up run 46302632842 on b51e2fe was in progress. Regression verification pending.

Separate mission throw-site diagnostics from ASan startup failures: build an unsanitized optimized executable with debug symbols after the title sanitizer run (even if it fails), then run level1 under GDB catch throw with a full current-thread backtrace. Keep sanitizer title diagnostics unchanged; no ownership bypass. Run 46302738808 on 8552edf had built successfully and was executing title at inspection. No runtime fix or verification claimed.

Diagnostic run [46302738808](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46302738808) on 8552edf reached GPU title shutdown: ASan reports heap-use-after-free in SurfaceView assignment in VD_sdl::quit:321, called by the last Comm_init destructor after Screen/static destruction. Run registered engine callbacks explicitly after game_main and before native/browser exit; make full Quit_man shutdown idempotent, retaining destructor fallback. This preserves callback order and avoids accessing destroyed renderer/cache statics. Existing title parity and ASan reproduction are the regression gates; not yet rerun. The mission sanitizer also reports a separate heap-buffer-overflow in Update::freez world.cpp:263 (copies size objects from index 1); audit level size/index semantics before changing snapshot/restore. Non-sanitized debugger run 46302892125 still in progress; exact CPU authority throw site not known.

Level snapshot fix: Level::read starts size at 1, allocates exactly size Lobjects in runtime, and operator[] accepts 0 < index < size. Update::freez/realase previously copied size objects from index 1 (ASan overflow in run 46302738808); copy size-1 objects in both directions and allocate the same byte count, preserving all valid object slots and excluding sentinel zero. Regression verification pending. Independent unsanitized GDB run [46302892125](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46302892125) identified the GPU authority throw: ChGun::draw_object (myweap.cpp:750) → Screen::check → SurfaceStorage::cpuRead. Next implement ordered GPU sample-LUT-and-fill dot operation: preserve legacy sampling of one index and replication across the full logical dot, including clipping/upside-down semantics, without CPU readback. Ordinary per-pixel LUT is not equivalent for mixed destination pixels. Title shutdown fix ad605cb still awaiting verification.

Phase 1 GPU authority fix: add canonical sampledEffect command, CPU oracle and GPU shader mode 9 (one-texel GPU-to-GPU snapshot, LUT and uniform destination fill). Screen::plot_sampled preserves the CPU check/plot pair, resolved bounds and upside-down sample row; ChGun::draw_object now uses it. Mixed-color nested-view fixture checks two ordered applications against explicit expected bytes and no CPU frame transfers. No runtime results yet; real mission may expose further unsupported operations. No fallback or simulation change.

Verified Release parity run [46303213911](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303213911) on c5f970b: six synthetic/desktop tests passed and gpu_title_parity passed; level1 still threw in the old ChGun path before 530e007. ASan Debug run [46303213889](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303213889) completed ten title captures (zero uploads, ten readbacks) and no reported ASan use-after-free, but explicit full engine shutdown deactivated Heap before later static destructors (Heap::free assertion active, 1mm:124). Narrow early shutdown to idempotent Spr::quit after Game::quit_all, restore original Comm quit-manager timing so Heap/log stay active until static destructors finish. Trigger diagnostics for renderer/game changes too. New revision not yet verified; packed RLE/FLC alignment UBSan reports remain open.

Verified run [46303392796](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303392796) on 530e007: build and six synthetic/desktop tests (including sampledEffect fixture) passed; title parity passed; level1 advanced from last capture 540 to 960 before another CPU authority exception. Audit found two identical LIGHT16 check/plot pairs in alienwea.cpp; migrate both to plot_sampled. These are confirmed unsupported visual CPU accesses, but exact next throw site awaits GDB run 46303664706. Do not claim mission completion. Debug title teardown revision 3b0588c not yet verified.

Runs [46303664691](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303664691) and [46303664706](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303664706) failed to compile 3b0588c because Spr::quit is private. Add public narrowly scoped Spr::shutdown_video(), called by game_main and the private registered quit callback; Video::quit retains its initialized guard. Include alienwea.cpp in diagnostic triggers. No runtime results from those runs; previous successful title parity remains historical evidence. New build pending.

Verified df3491a: [GPU parity 46303945679](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303945679) compiled, passed six synthetic/desktop tests and title exact parity; level1 CPU and strict GPU both completed in sync with equal capture sets and zero full-frame uploads, but first compared indexed frame 60 differed. [Diagnostics 46303945689](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46303945689) passed; title completed normally, GDB reached normal demo_check termination at sync 9315. Title still reported packed RLE/FLC alignment UBSan findings. Replace reported unaligned RLE count/length stores with byte copies, and FLC word-run accesses with memcpy; preserve native byte format and remove truncated short buffer offset in RLE length arithmetic. Extend parity harness to compare every capture and verify transfer counts even on mismatch; emit per-frame pixel counts, bounding boxes, sample indices and first difference mask in CI artifacts. New changes not yet tested. Phase 1 crash fixes verified on df3491a, sanitizer cleanliness still pending; phase 2 image parity investigation now actionable.

Phase 2 parity harness timing follow-up: the latest failed GPU parity run [46305121867](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46305121867) exposed timing-sensitive HUD differences. `Game::draw_snail` depends on measured FPS and wall time; silent sample playback (`SOS_NONE`) also uses wall time, driving mission dialogue visibility. Add explicit `replay_visual_clock=1` for fast silent replay only: advance silent sample time on mission ticks and render the snail at a fixed low FPS with tick-based animation. Both renderers still draw and compare the complete unmasked frame; normal gameplay, goldens and actual audio are unchanged. This controls known nondeterministic inputs, not proof of image parity. Build, replay sync, exact captures and transfer invariants remain to be verified.

Phase 2 extended replay preparation: parameterize the strict replay harness and add opt-in `FF_GPU_EXTENDED_REPLAY_TEST` registration for all eight original and four existing golden demos. Keep level1 as the default blocking gate while its deterministic timing revision is under test (run 46306907863). Extended cases retain exact index/BMP, sync and transfer assertions, independent preference/capture directories and no fallback. Registration is not execution or acceptance; enable and run the extended matrix after level1 is verified.

Independent Phase 3 preparation while level1 parity runs: extract the R5 drawable_view math into the existing geometry helper, with explicit invalid-dimension rejection. Add pure fixtures for 1080p/1440p/4K, sub-texel positions, a letterbox-excluded rectangle and expanded world extent. No production rendering path or gate order changes. Local build/runtime verification pending; phase 2 still blocks native rendering activation.

Independent Phase 6 preparation: extract only the GL-independent R9 AtlasAllocator from gpuConversion9 (not PackedSpriteCache or production dispatch). Extend gpu_cache fixture for page limits, shelf placement, pinned exhaustion, generation invalidation, stale releases and byte budget. No GL texture allocation or renderer activation changes; local execution pending. Level1 parity run 46306907863 still executing.

Verified 643f3f2: [GPU parity run 46306907863](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46306907863) completed successfully, including release build, six synthetic/desktop tests, strict title and level1 full replay exact indexed/BMP parity, sync and transfer assertions. [Diagnostics 46306907876](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46306907876) also succeeded (workflow success is not proof of sanitizer cleanliness). Enable all eight original and four golden demo parity cases in the independent GPU workflow, retain per-demo capture/difference evidence, and extend its timeout for serial runs. Extended matrix and newer head remain unverified; do not close phase 2 yet.

Phase 2 FLC portability follow-up: replace the remaining packed palette/FLI count and signed FLC delta word reads with memcpy-based cursor reads, eliminating the typed word-pointer union while retaining byte order, signed delta interpretation and cursor advancement. This is a decoder-only alignment cleanup, not a new rendering path. Current full replay matrix 46307369443 was pending at inspection; new changes require build, sprite golden, title/replay parity and sanitizer verification.

Phase 2 portable readback verification: source audit confirms separate desktop RED_INTEGER/UNSIGNED_BYTE and GLES RGBA_INTEGER/UNSIGNED_INT paths with top-down conversion and pack alignment. Enable the existing strict gpu_gl_es integration fixture in the dedicated Mesa/Xvfb parity workflow alongside desktop GL; failure is blocking and no fallback is accepted. Full replay matrix run 46307369443 built successfully and was running synthetic tests at inspection. GLES execution and current-head parity remain unverified; native GLES does not establish browser WebGL acceptance.

Phase 2 deterministic trace follow-up: add opt-in replay_sync_trace at the existing post-update checksum boundary, observing tick ordinal, Rand::curr_indx and legacy checksum without advancing RNG. Strict demo harness requires nonempty contiguous traces and exact CPU/GPU trace hashes in addition to existing independent recording sync, image parity and transfer assertions; preserve traces in per-demo evidence. This is not a full-world state hash or varied-cadence test. Build and runtime verification pending; full matrix 46307369443 still running.

Phase 2 cadence verification: parameterize mission_render_every in the strict parity harness, default 1. Register a level1 sparse (every fifth mission render batch) CPU/GPU pixel and transfer test with CTest fixture dependency on full-cadence level1, requiring the same tick/RNG/checksum trace across both cadences. The existing headless 0/10 separation cases remain unchanged. This is representative fast replay cadence coverage, not timed multi-frame interpolation coverage. New test not yet executed; full matrix run 46307369443 still in progress.

Independent Phase 3 preparation: add pure native quad projection to the existing viewport helper, with world 16.16 origin, world-unit extent, vertical mirroring and finite positive dimension checks. Preserve unclipped quad geometry so a future physical scissor does not distort artwork sampling. Add fixtures for fractional negative origins, nonuniform scale, mirroring, invalid dimensions and large fixed-point coordinates. No production dispatch changes; full Phase 2 runtime acceptance remains pending. New fixtures not yet executed.

Independent Phase 3 preparation: add pure drawable_scissor helper for half-open pixel-center clipping, adjacent boundaries, top-left to GL bottom-left conversion and clamping before integer conversion. Fixtures cover fractional and offscreen bounds, adjacent clips, huge coordinates and invalid input. Exact half-pixel convention is a proposed native-mode contract requiring real GL oracle validation; no production use or parity changes. Latest CI 46308390599 pending at inspection. New fixtures not yet executed.

Phase 1/2 FLC audit: fix a statically identified two-byte temporary-buffer overwrite in single-chunk literal frames (six-byte packed chunk header versus legacy size-minus-four read). Preserve existing file consumption, allocate the actual read length, and reject undersized chunk headers and literal payloads before copying. No decoder format or GPU activation change. Runtime reproduction and regression execution remain pending; latest diagnostic run 46308473168 completed successfully before this fix.

Phase 2 evidence: run 46308473183 passed release, all seven synthetic/desktop/GLES tests and title parity. All twelve mission cases failed during CPU trace continuity validation (e.g. level1 jumps to tick 215); sparse fixture blocked by dependency. This is not evidence of GPU pixel mismatches. Separate stdout/stderr capture, flush each opt-in sync record and report expected tick on failure. Suspected merged-pipe interference, not yet confirmed from raw artifacts. Preserve exact contiguous trace and hash assertions; rerun required. Latest FLC diagnostic 46308863068 completed successfully, not proof of sanitizer-clean execution.

Independent Phase 3 verification preparation: extend gpu_geometry with an exhaustive small-target pixel-center oracle over quarter-pixel clip boundaries, including empty and offscreen rectangles and GL Y inversion. No production dispatch changes. HEAD eabdd275 GPU parity run 46309239187 was in progress; diagnostic workflow 46309239190 succeeded (not proof of sanitizer cleanliness). Phase 2 remains open. New fixture not yet built or executed.

Phase 2 evidence: eabdd275 run [46309239187](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46309239187) passed all seven synthetic/desktop/GLES tests, title, all eight original demos, gray1/gray2/green3 and sparse level1 (13/14 real-game cases). net3 GPU aborted after capture 1200 with GPU sprite draw failed. Separate texture acquisition failure from GL draw failure, reporting asset, phase, revision, dimensions and definition length; add exact net3 replay to existing GDB diagnostics. Cache capacity, decode and GL failure remain possible causes; do not claim a fix before evidence. No fallback, no changed goldens. New changes not yet built or executed.

Phase 2 net3 diagnostic follow-up: distinguish sprite cache budget exhaustion, invalid dimensions/configuration, bounded RLE decode failure and GL texture creation failure; include occupied/budget bytes in strict acquisition errors. Add cache fixture assertions for failure reasons and clearing on success. No eviction policy or rendering behavior changed; net3 root cause not yet confirmed. Diagnostic run 46310900535 in progress at inspection; new fixture not yet executed.

Independent Phase 4 preparation: extract GL-independent R6 background_residual and clip_copy from gpuConversion6, including its original fixtures in the registered gpu_geometry test. Add exhaustive paired-source/destination clipping oracle on small surfaces and extreme signed coordinates. No production terrain dispatch, simulation, or parity change; activation waits for Phase 2. Prior 53241d5 parity run 46310719599 completed build and synthetic/desktop/GLES step successfully; mission parity and net3 diagnostics still running at inspection. New terrain fixtures not yet executed.

Phase 2/6 bounded immediate-use sprite cache: GDB run 46310900535 captured net3 at World::display → Screen::put → GpuBackend::sprite (asset 15973, phase 1, 417x339, definition 68206 bytes). The optimized stack does not distinguish acquisition vs draw failure. Independently remove the known fixed-budget dead end for immediate-use GL callers: optional LRU eviction retains the 64 MiB texture budget, decodes before eviction, and preserves default non-evicting cache semantics. Both existing GL acquisition callers submit draws synchronously; no queued texture handles. Add tests for recency, bounded occupancy, malformed/oversized requests and release counts. No confirmed net3 root cause or runtime result yet; newer reason-bearing diagnostic run 46311044425 still in progress. No CPU fallback, simulation or golden changes.

Phase 2/6 follow-up: reason-bearing diagnostic run 46311044425 reproduced the same net3 throw but stopped at __cxa_throw before the exception message was emitted. Continue after the net3 backtrace with the catchpoint disabled to preserve the eventual exception/exit message. Add actual GL/GLES eviction fixture using a two-pixel cache budget, five ordered draws with covered index zero, reacquisition of evicted assets, deletion before capture, exact indices and unchanged framebuffer-transfer counters during draws. No production behavior changed in this follow-up. LRU revision 640ffb6 parity run 46311390309 pending at inspection; no new runtime result or net3 fix claimed.

Phase 2 verification scheduling: run strict net3 parity as its own first gameplay step before title and remaining mission cases. Keep both steps blocking, run the remaining suite even if net3 fails, and retain all capture/log artifacts and the full-cadence fixture dependency. This shortens time to actionable evidence without reducing coverage or changing rendering. LRU diagnostic run 46311390415 still in progress and full parity 46311570275 pending at inspection; no new runtime result. Local checkout unavailable because github.com cannot be resolved in the execution environment.

Phase 2 CI repair and LRU evidence: 534d4be workflow run 46311708852 failed before executing jobs because the previous replacement expanded dollar-apostrophe regex endings into duplicated YAML suffixes. Restore the known-good workflow and insert the two intended blocking replay steps using literal slicing; check the unique analysis/artifact steps and anchored expressions. LRU diagnostic run 46311390415 reached the normal KbdStat::demo_check throw on net3 instead of the prior sprite throw. This is encouraging but GDB stopped before normal replay exit, image/trace comparisons and transfer checks; no full parity claim. No production changes in this repair.

Independent Phase 3 preparation: port R5 gpuConversion5 native indexed raster oracle to current drawable_view/project_quad and portable desktop/GLES readback. Exercise actual 1920x1080, 2560x1440 and 3840x2160 R8UI targets, covered zero, transparent texel, fractional displacement, stationary repeat and camera-relative invariance against full-target pixel-center oracle. No production activation or simulation changes. Current parity 46311821649 pending at inspection; this fixture not built or executed. Explicit full-target readbacks are test-only.

Phase 1/5 lifecycle regression: add three complete GL/GLES context destruction/recreation cycles with an active canonical pass, cached asset and stale view. Verify generation change, fail-closed old backend, invalid old authority/view, fresh pass and re-upload of same asset ID/revision with different bytes after context teardown. Prior diagnostic 46311570284 confirms net3 in sync to the end (1897 blocks), inferior exited normally; full parity still pending. Current 732e8f1 parity run 46312076909 in progress at inspection. New lifecycle fixture not built or executed. No production activation or simulation changes.

Phase 2/3 checkpoint: run 46312076909 at 732e8f1 passed build, synthetic/desktop/GLES tests (including LRU and native 1080p/1440p/4K oracle) and the dedicated strict net3 parity step. Remaining title/mission suite still running. Extract R5 Smooth::visual_position and shared resolve_object_position from gpuConversion5, preserving the exact existing integer rounding path; no new caller or production native activation. Inactive/null/screen-space queries leave outputs unchanged. New code not built or executed. Context recreation fixture in 0419d87 still awaits CI. No simulation or golden changes.

Phase 3 viewport contract preparation: add GL-independent RenderViewport/render_viewport separating physical drawable and destination letterbox from legacy picture dimensions and world extent. Hires artwork scale is divided out exactly once; local scene projection excludes presentation offset. Test 1–4 legacy scales, HiDPI drawable, widescreen, 4:3 stretch and invalid/overflowing destination bounds. No production dispatch yet; full parity run 46312076909 passed net3, remaining suite still in progress at inspection. New fixture not built or executed.

Phase 3 device contract: route strict indexed VD_sdl presentation through RenderViewport constructed from actual drawable layout and logical screen_sx/screen_sy, without inferring world dimensions from CPU scale. Existing parity root stays legacy-sized and presentation uses the same rectangle; zero-sized minimized output remains a no-op. Add geometry fixtures for device-facing logical extents and invalid layouts. No native target activation or simulation changes. Run 46312076909 net3 and synthetic steps passed; remaining suite in progress. New code not built or executed.

Phase 3 canonical fractional sprite slice: define fractional16 command origin as root-local physical 16.16 pixels, with independent nativeW/nativeH and unchanged scaled artwork extent for RLE decode. GpuBackend accepts fractional sprite commands on full root, preserves clip and mirror, rejects legacy byte-offset shadows and other fractional operations fail-closed. Add GL/GLES command-stream oracle with fractional position, nonuniform extent, scale 3 artwork, clipping, mirror and covered zero; verify unsupported shadow invalidates pass. No production emitter or native root activation; remaining parity suite 46312076909 still running. New code not built or executed.

Phase 3 geometry adapter: add native_sprite_geometry and checked physical_fixed16 encoding for canonical fractional sprite origin, extent and top-left clip. Original hires texel offsets are applied after camera subtraction, avoiding double Screen::k and signed overflow. Tests cover near-limit camera invariance, anisotropic projection, fractional clip and invalid input preservation. Still no production emitter or native activation; CI 46312076909 remaining missions running, new code not built or executed.

Phase 3 command adapter: apply_native_sprite_geometry bridges projected geometry to canonical Command while preserving scaled artwork decode extent, scale, asset identity and LUT. Reject non-full-root, double conversion, invalid clip and legacy shadow before mutation. Existing GL/GLES fractional sprite oracle now uses adapter, tests rejection and unchanged decode dimensions. No production emitter/native activation yet. Run 46312076909 remaining suite still in progress; new fixture not built or executed.

Phase 3 end-to-end fixture: fractional canonical sprite GL/GLES test now uses native_sprite_geometry with signed world/camera coordinates, native viewport, original texel dimensions and logical clip, then apply_native_sprite_geometry and GpuBackend. Independent expected physical bounds and mirrored pixel-center oracle; scale 3 decode remains separate. Production emitter still disabled. Diagnostics at e6613bc completed successfully, but not full parity evidence; remaining parity suite 46312076909 still running. New fixture not built or executed.

Phase 3 native rectangle/effect slice: project_native_rectangle converts logical half-open rectangle to clipped physical pixel-center coverage for canonical rectangle and indexed LUT effect commands. Full native root required; invalid geometry rejected before mutation. GL/GLES fixture checks nonuniform scale, overlapping ordered LUT, offscreen clipping and failure preservation against independent per-pixel world oracle. No production native activation; run 46312076909 remaining suite still running. New code not built or executed.

Phase 2 evidence: full GPU parity run 46312076909 on 732e8f1 completed successfully including build, synthetic/desktop/GLES, dedicated net3, title and remaining mission parity, analysis and evidence upload. This does not certify subsequent commits or physical GPU drivers. Phase 3 glyph slice: allow fractional16 full-root glyph commands through existing geometry adapter, preserve original mask/scale and cache identity, draw clipped native quad with mirror and ink zero. GL/GLES oracle checks fractional nonuniform extent, clip, mirror and covered zero. New code not built or executed; production native activation still disabled.

Phase 3 sampled-effect slice: project_native_sampled_effect maps a logical sample point to a containing physical pixel and projects the destination rectangle using existing pixel-center rules. Full same-root source required; reject invalid samples without mutating command. GL/GLES test samples inside destination, checks ordered snapshot semantics and zero implicit frame transfers. Native production emitter still disabled; new code not built or executed. Full parity evidence remains 732e8f1; bf13848 parity running at inspection.

Phase 3 native copy slice: project_native_copy maps same-root logical copies to integral physical translations, clips source and destination together and preserves snapshot/legacyRows and transparency semantics. Fractional physical translations and independent source scaling are intentionally unsupported; reject before mutation. GL/GLES fixture tests clipped overlapping keyed snapshot and no implicit frame transfers. Run 46313516740 at bf138481 passed build, synthetic/desktop/GLES and net3; remaining suite running. New code not built or executed; no production activation.

Phase 3/4 shadow preparation: native_shcopy_spans projects original RLE fill/literal traversal onto physical pixel-center bounds with explicit x/y source translation. Validate entire definition and all source coordinates before publishing ordered spans; no GL calls or production activation. Geometry fixture compares integer-scale span ordering with legacy walker and fractional coverage/invalid-source rejection. New code not built or executed; bf13848 parity remaining suite still running.

Phase 3/4 native shadow slice: wire native_shcopy_spans to ordered GL per-pixel copies and canonical fractional sprite mode 4, requiring explicit nativeShadow and physical source translation (no legacy byte offset). Preserve old legacy path. Add GL/GLES dependency-chain oracle and transfer checks. This correctness-first path is not optimized; native production emitter remains disabled. New code not built or executed. bf138481 parity remaining suite still running.

Phase 3 logical/physical bridge: project_native_legacy_command converts canonical legacy picture subview clear, rectangle, LUT, sprite and glyph commands to separate physical root. Preserve original artwork dimensions, project subview clip and avoid CPU fallback. Reject copy/sampled/shadow until explicitly mapped. GL/GLES fixture exercises logical subview clear and glyph on nonuniform physical root. Not bound to production Screen yet; new code not built or executed. Full parity remains confirmed at 732e8f1; bf138481 remaining suite in progress.

Phase 3 logical source bridge: map same-root sampledEffect and integral-translation copy from distinct logical subviews to physical root; sample the center of the original logical pixel, preserve copy order/transparency, reject unresolved source/clip and unsupported independent source. GL/GLES fixture checks original sample and copied pixels using independent oracle. New code not built or executed; native production binding remains disabled. bf138481 remaining parity in progress; 1c91168 crash diagnostics successful but not full parity evidence.

CI correction: run 46314577988 on b25ebd1 failed at compile of gpu_gl_test.cpp (three invalid SurfaceView constructors). Use validated root.subview() API. Also compare ordered pixels rather than span grouping in native shadow geometry oracle, since scale 1 legacy literal runs coalesce. No production changes. Corrected tests not yet rerun; strict parity steps in failed run were skipped.

Phase 3 logical shadow metadata: typed shadow emitter records original signed 2D logical translation alongside unchanged byte offset. Logical-to-native adapter validates consistency and maps exact integral physical translation, rejecting ambiguous/missing metadata and fractional offsets. No production native activation; corrected fixture CI 46314795072 building at inspection. New code not built or executed.

CI triage: b703e3a run 46314795072 built successfully and passed net3, but synthetic/GL/GLES step failed. Running job logs return BlobNotFound, so exact failing fixture remains unknown. Remove exact raster-edge ties from logical glyph fixture while preserving nonuniform scale and add named failure output for each GL fixture. This is diagnostic hardening, not a confirmed fix of the failing CI. New changes not run.

Phase 3 scoped native binding: add NativeCommandBackend and optional dual-root ScopedRenderTarget constructor. Logical visual token remains CPU-inaccessible; projected commands use physical GPU root, explicit full-root physical capture and unscaled presentation, separate CPU surfaces unchanged, unsupported operations throw. Synthetic GL/GLES fixture exercises dispatch and capture. VD_sdl activation and physical capture dimension plumbing still pending. New code not built or executed; previous synthetic regression unresolved.

Phase 3 experimental VD_sdl activation: explicit gpu_native=1 selects strict hires GL with separate logical visual token and physical drawable destination-sized scene, NativeCommandBackend and dual-root binding. Existing gpu_indexed parity and default CPU selection unchanged. Capture IDX/BMP uses physical dimensions and disables legacy block downscale in native mode; teardown invalidates logical token after unbinding. Runtime drawable resize currently fails explicitly through native presentation size check; unsupported copy/shadow variants also fail rather than fall back. Experimental path not acceptance-ready. New code not built or executed; prior synthetic regression unresolved.

Phase 3/5 native resize: refresh_native_target rebuilds physical root at Screen acquisition when destination dimensions change, retaining logical token and invalidating old physical generation. No CPU seed or readback; minimized drawable retains last valid root; mismatched presentation is skipped until next acquisition. Replacement starts cleared, so partial redraw/menu preservation is not yet guaranteed; initial minimized startup still rejects. New code not built or tested. Previous synthetic failure unresolved; parity workflow 46315697164 queued at inspection.

Phase 3 native replay gate: opt-in FF_GPU_NATIVE_REPLAY_TEST registers gpu_native_level1 and GPU workflow runs it independently of parity failures. Compares contiguous CPU/native simulation traces and capture frame sets, checks native activation, IDX size against BMP dimensions and exact explicit readback accounting. No legacy pixel equality requirement. Fixed drawable resolution matrix still pending; this first smoke gate uses the default window. New test not run; earlier synthetic regression unresolved.

Phase 3 resolution matrix: test-only gpu_test_window_w/h request a windowed native drawable; actual drawable must match exactly. Registered level1 acceptance at 1920x1080, 2560x1440, 3840x2160 under sufficiently large Xvfb; verify capture is within drawable and fills at least one axis (one-pixel rounding tolerance), in addition to existing trace and transfer checks. Letterbox aspect is preserved, not stretched to fill both axes. New matrix unexecuted; previous parity workflow 46316127970 still setting up, synthetic regression unresolved.

Phase 3 native independent copy: project CPU-authoritative source subviews to fractional physical destination geometry, retain original packed source dimensions and keyed transparency using a nearest-index shader mode, no CPU destination scaling or full-frame transfer. GL/GLES fixture covers padded source stride, subviews and zero key. Same-root fractional translation remains unsupported. New code not built or executed; prior synthetic regression unresolved.

Phase 3 fractional same-root copy: define nearest indexed source by floor(destination pixel center + physical translation), ties toward increasing top-left coordinate. Pure translation reduces to a constant integer offset, preserving paired clipping and existing snapshot/ordered row GL operations. Extend synthetic fixture with both signs, half ties and overlap orders. This is native-only sampling, not a change to legacy parity. Fractional shadow projection still pending. New test not built or executed; previous synthetic regression unresolved.

Regression fix: crash diagnostics 46316543480 built successfully but strict title and net3 aborted with GL operation failed. Source inspection found mode 10 branch accidentally inserted into prototype RGB sprite shader (undeclared uniforms/output), not indexed scene effect shader. Move it to scene_effect_fragment; legacy prototype unchanged. This is a concrete shader defect; rerun required to verify all failures resolved. Fractional shadow work deferred to prioritize parity.

Phase 3 fractional native shadow projection: use the same pixel-center nearest-index displacement as same-root copy, leaving fractional sprite coverage and ordered shadow execution intact. Add 35 signed translation cases at nonuniform 17x12/10x8 scaling including half ties. Legacy byte-offset validation remains mandatory. New projection test unexecuted; shader regression fix a85694f still awaiting CI, no parity acceptance claimed.

Phase 4 preparation: optional signed 16.16 destination-view-local legacy picture sprite origin in Command, consumed only by the native adapter and cleared after physical projection. Existing parity rectangle and decode dimensions retained; non-sprite metadata rejected. Projection fixture covers negative local origin, subview offset, nonuniform scale, clipping and default integer behavior. No production emitter activated yet; previous shader/copy regression verification pending. New code not built or executed.

Phase 4 experimental world-object emitter: Screen stores exact visual shift alongside unchanged legacy fine shift; Smooth::view_object obtains interpolated object/camera 16.16 positions only for native-owned Screen; uniput attaches exact local origin and uses exact coverage culling, with inverted Y correction when upside down. Integer fine setters, clear and initialization reset exact metadata; radar fine_at remains legacy. Native-only activation, no simulation changes. New code not built or executed; production motion, terrain/parallax and earlier parity regression remain unverified.

Phase 4 terrain/parallax planes: retain exact signed 16.16 residual in each prepared PlaneTransform relative to the unchanged legacy gather origin, derive from interpolated camera and plane multipliers; World::display forwards it through Screen::set_fine_exact only for native-owned surfaces. Existing gather, simulation activation and CPU/parity integer shifts unchanged. Separate backdrop/fog/cloud paths and edge coverage validation still pending. Fixed-point residual truncates the scaled camera product toward zero at 1/65536 picture pixel. New code not built or run. Crash diagnostics 46317047603 on 15a3b1e succeeded; full parity and native acceptance still pending.

Phase 4 independent parallax effects: Background, Fog and Cloud draw paths now use exact signed 16.16 camera residuals via native-owned Screen; preserve integer shifts for CPU/parity, original backdrop margin clamp and cloud velocity multipliers. Fog rechecks periodic anchor with exact residual to avoid wrap seam. Snow-specific background path unchanged. No changes to tick state or RNG. New code not built or executed; coverage tests, background gather bounds and full native acceptance pending.

Phase 4 snow backdrop: share Background::set_visual_origin between normal and Snow::draw_snow paths, retaining exact native shift, margin clamp and legacy integer path, including weather LUT branches. Snow::draw_2plane inherits exact terrain origin; snow particle plotting unchanged. New code unbuilt/untested. Crash diagnostics 46317560478 on 7e690d7 and 46317263031 on 2d21a0d succeeded; full parity and native acceptance pending.

Phase 4 native terrain seam fixture: render a fully covered grid of original 2x2 RLE tiles via logical exact-origin projection at 2.5x drawable scale, four signed quarter-pixel camera residuals, including negative origins and all viewport edges. Capture every physical index and reject gaps. Uniform tile color detects gaps, not overlaps; distinct-index overlap and gameplay coverage still require tests. New fixture unbuilt/unexecuted. Crash diagnostics 46317748433 on 58a165e succeeded; full parity still pending.

Phase 4 terrain seam oracle strengthened: 80 distinct tile indices, forward and reverse traversal for four signed fractional camera shifts; independent inverse pixel-center mapping checks every physical pixel (9600 comparisons). Detects gaps, wrong tile ownership and overlaps hidden by draw order. No production changes. New fixture unbuilt/unexecuted; gameplay terrain and object relative-motion acceptance remain pending.

Phase 4 relative motion fixture: two distinct RLE markers represent terrain and world object, projected through the logical exact-origin adapter at 2.5x drawable scale. Five signed camera residuals crossed with three independent object shifts; inverse world-coordinate oracle checks 14400 physical indices. Synthetic fixture does not exercise Smooth/World production emitters; gameplay replay remains required. New test not built or executed. No production changes.

Native acceptance diagnostics: run 46317560473 on 7e690d7 passed release build, synthetic desktop GL/GLES and strict net3; experimental native replay and resolution matrix failed. Job log API returned 404 BlobNotFound, so exact failure is unknown. Extend native adapter projection and GPU execution logic-error messages with command geometry, mode, asset, shadow, source and root metadata; no fallback or render behavior changes. New code unbuilt/unexecuted; native acceptance remains blocked.

Native replay isolation: add a bounded GDB level1 native replay step to the independent crash diagnostics workflow, immediately after the release-with-symbols build and before legacy mission diagnostics. Capture exception backtrace, child result, activation and replay completion; preserve native log/captures with existing artifact step. Extend path triggers to smooth/neutral and native acceptance script. Existing strict indexed checks retained. Workflow not executed yet; this diagnoses rather than fixes native acceptance failures.

Native replay harness hardening: use a distinct native_enabled flag instead of the backend name, quote the backend comparison, and verify activation independently for each replay (CPU must not activate native, native must activate). Include capture filename and requested dimensions on resolution failure. This is test-only; not a confirmed fix for native replay failure. New script unexecuted; independent native crash diagnostics still pending.

Native replay evidence hardening: write stdout, stderr and process result before activation or success assertions, so early failures retain artifacts. Simplify letterbox edge condition without changing accepted dimensions. No production changes; new script not run. Independent native GDB replay 46318895624 still running at last check; its log API unavailable. Native acceptance remains open.

Native replay evidence: independent GDB step in run 46318895624 (0ee2c6b) succeeded, confirming native activation and replay completion with smooth=0 at default window size. Full workflow still running at observation; no trace/transfer/resolution acceptance inferred. Allow 480 seconds for software-GL native replay and 720 at 2160p, retain 240 seconds CPU budget, increase CTest enclosing limits accordingly. This is a bounded harness adjustment, not a confirmed root cause of earlier failures; no logs available for those failures yet. New harness not executed. Correct prior relative-motion fixture count: 15 cases * 1200 pixels = 18000 comparisons (not 14400).

Phase 4 production acceptance: register gpu_native_level1_smooth as a separate CPU/native deterministic replay with smooth=1 (fine positions, not wall-clock inter-frame scheduling). Reuse full trace, frame-set, dimensions and transfer assertions and collect artifacts through existing native glob. CI runs it even if preceding native replay fails. Existing smooth=0 baseline retained. New test not built or executed; no acceptance claim; smooth=2 scheduling still needs separate coverage.

Phase 4 production smooth diagnostics: add independent bounded GDB native level1 replay with smooth=1 to crash diagnostics, distinct logs/captures and activation/completion checks, even if preceding native replay fails. Preserve smooth=0 and legacy checks. No production changes. New diagnostic not executed; smooth=2 and complete acceptance remain pending.

Phase 4 deterministic interpolation probe: explicit replay_interpolation_probe=1, gated by fast, replay_visual_clock, sos_none, untimed/non-headless and smooth=2, samples alpha=0.5 only with consecutive tick snapshots. No extra render scheduling or simulation steps. Add CPU/native midpoint acceptance with mandatory activation marker and existing trace/transfer assertions. Timed smooth=2 scheduling and actual intermediate-frame cadence still untested. New code not built or executed.

Phase 4 midpoint replay evidence: count interpolated frames per mission and separately count those without a preceding simulation step; reset at mission start/end and log totals. Require at least two midpoint frames, valid subset counts, and matching CPU/native cadence in the deterministic acceptance test. This does not require actual between-tick scheduling (untimed replay); timed scheduling remains open. New changes not built or executed.

Phase 4 deterministic no-step render probe: under the explicit fast/visual-clock/sos_none/untimed/non-headless smooth=2 diagnostic gate, render one additional frame per rendered simulation batch without polling input or advancing simulation. Sample alpha=0.25 after the step and alpha=0.75 on the no-step frame; require nonzero between-frame counts and matching CPU/native cadence. Existing midpoint test name/log retained for compatibility. No changes to ordinary timed scheduling. New code not built or executed; capture cadence, visual-only side effects and full trace invariance must pass before acceptance.

Phase 4 cross-mode determinism: use the smooth=0 CPU trace as a CTest fixture for smooth=1 and deterministic smooth=2 acceptance. Compare both CPU and native hashes against that reference, not merely against each other, so shared visual side effects cannot silently change simulation. Missing reference is fatal; fixture runs automatically for selected smooth tests. This adds a baseline dependency and may repeat baseline in separate CI invocations. New tests not executed; production simulation untouched.

Phase 4 CI fixture reuse: run smooth=0, smooth=1 and deterministic smooth=2 in a single CTest invocation, so the shared baseline is executed once and fixture dependencies are respected. Keep resolution matrix independent even on failure. No acceptance criteria removed. New workflow not executed; dependent smooth tests are intentionally skipped if the reference fixture fails.

Build regression repair: diagnostic runs 46320179991 and 46320030011 failed debug/release compilation because game.cpp accessed private Smooth::smooth_mode. Expose a read-only predicate for FRAMES and use it in the replay probe gate. Earlier native acceptance run 46317560473 failed with Native backend not activated, not timeout; independent run 46318895624 completed native level1 (4278 blocks) and net3 (1897 blocks). Full strict title/remaining mission parity passed on 7e690d7. New repair not built; native acceptance and newer synthetic failures remain open.

Phase 4 relative-motion fixture: use even logical Y origins to avoid exact outer-edge pixel-center ties at 2.5x with zero camera displacement. Preserve all 15 camera/object motion combinations and 18000 pixel comparisons; report first mismatch with camera, motion, physical pixel and both indices. This isolates the geometry oracle rather than changing production rasterization; exact-edge coverage policy remains separate. New fixture not executed; the prior synthetic failure has not yet been attributed conclusively to this tie.

Native acceptance harness: explicitly set modern CMake script policies (3.16 minimum) so quoted backend name comparisons are not implicitly dereferenced by legacy CMP0054 behavior. Record backend, gpu_native flag, smooth mode and window args before each replay in both CI output and configuration.txt. Explicitly match native activation against the log value. This improves reproducibility of activation failures; prior failure not conclusively attributed to CMake policies. New script not executed; no production changes.

Native configuration regression: add gpu_native_configuration, a no-game/no-GL CMake script probe of the actual replay configuration loop, asserting CPU/native flag selection, smooth=2 interpolation flag, and native-only 1920x1080 window arguments. Probe avoids deleting or writing replay directories. Include in synthetic CI selection. New test not executed; activation of the real renderer remains a separate acceptance requirement.

Native resolution acceptance follow-up: enforce the square-pixel 640x400 replay aspect and expected letterboxed extent (one-pixel truncation tolerance) for requested physical drawable sizes. Extend the existing no-GL configuration probe with 1080p/1440p/2160p, pillarbox/letterbox and negative stretched/undersized cases. Test-only change; no production rendering or goldens modified. At inspection HEAD 63fc4fc CI 46321004598 and GPU parity 46321004547 were pending; diagnostics 46321004544 running. Current-head acceptance remains unverified.

Phase 6 fractional scratch follow-up: replace full-scene snapshots for fractional dependent effects with outward-rounded quad bounds plus existing one-texel guard, keeping original scratch coordinates and signed source offsets. Integer positive-width behavior unchanged. Geometry test checks signed fractional/mirrored quads, edge clipping and translations against an independent pixel-center containment oracle and bounds a small 4K effect. Production optimization is experimental until strict GL/GLES and replay tests pass; no physical GPU speedup claimed. Diagnostics 46320814750 succeeded on 2640732; parity for later revisions still pending at inspection.

Phase 6 fractional scratch GL regression: add real dependent mode 3/5/6 draws on a patterned odd-sized indexed root, with fractional origins, clipping, mirrored coverage and noncommutative LUTs. Compare each ordered draw against an independent pixel-center CPU oracle, including covered index zero and transparent holes. Registered in the existing desktop/GLES synthetic test. No production changes in this follow-up. Diagnostics 46321004544 succeeded on 63fc4fc; parity 46322079175 for bd3bd73 was pending at inspection. New fixture not yet executed; no acceptance or performance claim.

Phase 5 native resize lifecycle follow-up: skipped native presentation on minimized or changed drawable now still calls browser_next_frame and accounts elapsed presentation time; no layout on nonpositive native drawable and no resize during present. Add synthetic GL/GLES physical-root replacement fixture at three sizes, preserving logical nested views, rejecting retired physical generations, checking full indexed output and exactly three explicit readbacks with no uploads/seeds. This models frame-boundary replacement, not an actual SDL resize/browser context-loss test. Current HEAD dd48f1a parity 46322231780 and CI 46322231776 pending; new changes not built or executed. No simulation changes.

Phase 5 context-loss prerequisite: add vd_gl_quit_lost to abandon asset and scene handles without GL deletes, invalidate scene generation, clear palette/program/texture state and dispose of the SDL context wrapper. Extend existing context recreation fixture to alternate normal and abandonment teardown, check generation immediately and verify repeated loss teardown is harmless. This simulates abandonment on a live desktop/GLES context; actual browser context-loss detection, safe reconstruction and scheduling are not connected yet. At inspection CI 46322349609 and parity 46322349650 on ad6c31a pending; no build/runtime validation of new change.

Phase 5 browser loss detection: install sticky webglcontextlost event flag in pre.js; query through browser compatibility API (native/Node false); guard SDL screen acquisition, presentation and diagnostic capture before issuing GL commands. On detection abandon lost context and invalidate persistent bindings, then fail explicitly with restart required. No CPU fallback or automatic scene reconstruction yet; browser events and shutdown paths need real WebGL testing. HEAD 2f530be parity 46322482298 and CI 46322482297 pending at inspection. New code not built or executed.

Phase 5 lifecycle follow-up: handle sticky WebGL loss during video teardown even if no render boundary runs first; abandon GL resources before backend destruction, force window teardown instead of retaining a dead context across mode switches, and reject opening a replacement on the same lost page. Tighten native physical root validation to reject partial top-left subviews, with synthetic regression. Automatic recovery of GPU-only scene remains blocked on complete redraw contract and actual browser tests; do not fabricate CPU authority. CI 46322611197 and parity 46322611200 pending on 480167e, preceding runs cancelled. New code unbuilt/untested.

Phase 5 renderer selection: port case-insensitive configuration parser from pinned R8 with conservative auto=CPU policy; integrate desktop/browser SDL selection via [Mods] renderer and renderer CLI override, retain legacy parity/native diagnostic flags and reject explicit CPU conflicts. Explicit gpu selects native strict path; existing GL failure rules unchanged. Headless/Node device selection is unchanged; explicit renderer validation there remains pending. Add context-free parser test to CTest. CI 46322783376/parity 46322783373 pending on e4e3e08; new code not built or executed.

Phase 5 headless configuration: resolve saved GPU preference to CPU for headless runs, reject explicit GPU CLI/legacy GPU flags without drawable, and freeze resolved selection on first device use to avoid repeated registry/command-line parsing during draws. Extend context-free config tests for six headless cases. CI 46322948303/parity 46322948383 pending on 0341c54; new code not built or executed. Actual Node runtime rejection still needs integration validation.

Phase 6/R9 performance prerequisite: port pinned 5003c5b shelf allocator, packed sprite cache, contiguous batch planner and optimization fixture. Add terminal cache abandonment for lost context and mock upload tests for covered zero, cache hit, page reuse, pin exhaustion, stale generations and no stale deletes. Register context-free CTest. Production GL still uses individual textures; shader atlas coordinates, upload callbacks and actual batching remain to integrate. CI 46323045024/parity 46323045064 pending on 0c555ba; new fixture not executed.

R9 atlas GL prerequisite: add lazy 1024-side RG8UI pages bounded to 16 MiB and GL_MAX_TEXTURE_SIZE, subregion uploads, immediate opaque atlas draw and explicit per-draw origin/extent clamp. Standalone draw resets atlas uniforms. Shared asset invalidation and normal/lost context cleanup cover both caches. Synthetic GL/GLES fixture interleaves packed and standalone draws, coverage zero/hole and revision change. Production canonical dispatch and LUT atlas sampling not enabled yet. CI 46323158898/parity 46323158889 pending on 78369b1; new code not built or executed.

R9 atlas effect follow-up: add immediate clipped atlas draws for modes 0/1/2/3/5/6, reuse existing LUT and destination scratch path without changing ordering, reset region uniforms on standalone draws, reject unsupported backing-copy modes. Synthetic GL/GLES fixture compares a mixed sequence of atlas and standalone operations against standalone output with fractional origins, mirrored coverage and asymmetric LUTs. Canonical gameplay dispatch remains unchanged. CI 46323306061/parity 46323306123 pending on c8218b9; new fixture not built or executed.

R9 production dispatch follow-up: explicit gpu_atlas=1 on strict indexed/native device constructs GpuBackend with immutable atlas option; canonical sprite modes 0/1/2/3/5/6 route through clipped atlas API, mode 4 retains ordered shadow path. Atlas errors fail strict commands, no implicit standalone or CPU fallback. Default unchanged. Existing mixed CPU/legacy walker oracle runs twice (standalone and atlas). CI 46323450215/parity 46323450143 pending on 020b4af; new commit not built or executed. Oversize handling, actual gameplay atlas parity and batching remain pending.

R9 instancing slice: explicit gpu_batch=1 requires gpu_atlas=1 and strict GPU. Consecutive opaque commands with identical asset/revision/definition/dimensions/clip queue up to 32 quads, submit via glDrawArraysInstanced with uniform quad array. Flush before other operations, capture and presentation; discard retired/failed pass. No GL handle retained across cache lookups. Mixed oracle also runs batch path; dedicated fixture checks 35 instances, dependent LUT barrier, capture flush and three instanced submissions. Same-page different-asset batching and complete performance telemetry remain pending. CI 46323544936/parity 46323544972 pending on 2cba8a9; new code not built or executed.

R9 mixed-asset instancing: per-instance atlas regions in vertex/fragment shader, contiguous same-page draw groups and pin guard across cache lookups. Page changes or pinned allocation exhaustion flush in original order. Backend queues owned definitions for up to 32 compatible clips; fixture alternates two assets and still expects three draws including LUT barrier/capture. No production performance or runtime validation claimed. CI 46323699054/parity 46323699010 pending on f1e1866.

R9 telemetry: cumulative attempted indexed scene/presentation draws, instanced draws/instances, atlas hits/misses, RG8UI upload bytes (atlas and standalone), R8UI scratch copy bytes, current/peak reserved atlas bytes. gpu_perf_stats=1 logs at strict video teardown, existing transfer report unchanged. Dedicated mixed-asset batch fixture checks counter deltas including LUT scratch copy. These are logical submission/byte counters, not GPU timings or driver allocation. CI 46323836836/parity 46323836867 pending on 6543c06; new code not built or executed.

R9 verification: add opt-in FF_GPU_OPTIMIZATION_REPLAY_TEST / gpu_demo_level1_optimization_parity, reusing the strict CPU oracle for standalone GPU, atlas and batch configurations. Require full contiguous equal tick/RNG/checksum traces, exact sparse IDX/BMP hashes, no framebuffer seed/upload, capture-only readbacks, explicit feature activation and nonzero atlas/instancing telemetry. Retain per-backend reports. Independent GPU parity workflow includes this matrix and context-free optimization/config tests. CI 46323957040/parity 46323956930 pending on f6ac5c2; matrix not executed, native optimization replay and actual hardware benchmarking remain pending.

Only update this table when evidence changes. Record commit, exact test command/result, blockers and remaining work here (or in a linked dated test-result file, not a new competing roadmap). Latest audit used 291be2f and checked 21 branch histories, file inventories, reports and selected implementation files; not an exhaustive line audit or runtime validation.

## Architecture and ownership

```text
CPU simulation (fixed ticks, authoritative)
  -> confirmed snapshots + presentation clock (existing Smooth)
  -> visual state (interpolation / extrapolation / optional prediction)
  -> RenderViewport + camera / per-layer / UI transforms
  -> ordered ff_render::Command, SurfaceView, asset revisions
  -> CpuBackend (reference) OR GpuBackend (GL/ES/WebGL)
  -> indexed scene -> palette resolve -> physical drawable
```

Use existing 1sp_render.h/.cpp, SurfaceStorage, SurfaceView, Backend, CpuBackend and Queue. Extend, do not duplicate. Root identity and generation, root-relative clipping, retained assets/LUT snapshots, explicit ownership and transfers. CPU borrows only when authoritative. Preserve FIFO painter order and distinguish snapshot vs legacy-row copies. Do not sample attached output texture. Invalidate handles/queued commands on context loss; never upload stale CPU pixels. Asset ID + revision + phase + artwork type + definition mirror, six slots per phase. Collision mode 7 and collision surfaces always CPU. Keep CPU walker as independent oracle.

Coordinates: signed 16.16 world positions; subtract camera before float conversion. Hires art is two texels/world unit. Parity mode retains resolved integer picture coordinates and legacy fine origins; native mode draws into the physical destination rectangle (letterbox excluded), without applying Screen::k twice. Independent layer transforms, viewport center/extent/zoom, explicit screen-space HUD vs world markers, separate input inverse mapping. Preserve palette-index zero coverage and original silhouettes. Optional reconstruction blends resolved RGB, not palette indices.

## Work queue — implement in order

The checklist below retains original phase exits; the current CPU sibling audit above supersedes historical task ordering and stale status labels. Implement in the revised order above. Historical checked items retain their original evidence, not current-head acceptance. The ten phases below refine the original A–I gates, not a competing roadmap. A checked item means the stated evidence exists; a partially implemented feature is not an accepted gate. P0 is mandatory correctness/core functionality, P1 required presentation/performance work, P2 optional.

| Phase | Original gate | Priority | Status |
|---|---|---|---|
| 1. Runtime crash fixes | A/B | P0 | Title and level1 crashes fixed; net3 completes normally with LRU; lifecycle regression pending |
| 2. Complete indexed GPU parity | A/B | P0 | Complete strict GPU parity workflow passed on 732e8f1 (46312076909); newer commits pending |
| 3. Native drawable rendering | C | P0 | Experimental native GPU dispatch implemented; reconcile CPU donor geometry/oracle; acceptance open |
| 4. Fractional movement and terrain | C | P0 | Partial GPU implementation; CPU donor phases/weather/copy fixtures to reconcile |
| 5. UI, configuration and lifecycle | D | P0 | Config and loss fail-closed implemented; donor restart/recovery adaptations pending |
| 6. Performance | E | P1 | Opt-in atlas, mixed-asset instancing, counters and replay matrix implemented; current build/performance unverified |
| 7. Active prediction | F | P1 | CPU donor gated implementation available; shared extraction and acceptance pending |
| 8. Zoom-out | G | P1 | CPU donor gated implementation available; shared extraction and GPU world/HUD scope pending |
| 9. Optional RGB reconstruction | H | P2 | Not integrated; not a release blocker |
| 10. Final acceptance | I | P0/P1 | Not acceptance-ready |

### Phase 1 — Fix runtime crashes (A/B, P0)

- [x] Reproduce both failures in real gameplay CI and expose process logs.
- [x] Add dedicated ASan/UBSan Debug build and GDB diagnostic workflow (8dde594).
- [ ] Verify diagnostic workflow execution; obtain precise allocation/free and throw-site stack traces.
- [x] Identify and fix the title shutdown heap corruption (`corrupted double-linked list`); audit SurfaceStorage, SurfaceView, last_screen, asset caches and destruction order. Do not assume a particular root cause before evidence.
- [x] Identify exact level1 caller of `CPU surface not authoritative`; migrate remaining visual CPU access to ordered typed commands or explicitly justified region transfers. Keep collision/simulation CPU-only.
- [ ] Add regression tests for both fixes, including repeated mode teardown and stale views where applicable.
- [x] Run strict title and mission successfully to completion, without hidden fallback or ownership bypass.

Exit: both real GPU processes complete normally; no sanitizer errors in the relevant paths. Current diagnostic run [46302244898](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46302244898) was in progress at inspection. Diagnostics are not fixes.

### Phase 2 — Complete indexed GPU parity (A/B, P0)

Sources: R1–R4, R6–R7 and existing Screen operation inventory.

- [x] Establish canonical persistent GPU root and synthetic/desktop regression group (6/6 in run 46300304489).
- [ ] Complete baseline CPU golden regression and portable desktop/GLES integer readback; test odd widths, padding, top-down orientation and real drivers.
- [ ] Audit asset revisions, direct CPU visual borrows, shadow-copy callers and temporary source lifetimes; retain exact legacy row/snapshot ordering.
- [ ] Complete GPU terrain/static/dynamic ordering, fog, snow, cloud, lightning, radar and special effects; preserve original LUT and covered-zero semantics.
- [ ] Keep FLC decoding on CPU; upload only changed decoded regions through explicit ownership/commands. Complete font/capture/transition paths required for parity.
- [x] Pass title ten-frame raw index and BMP comparisons (643f3f2, run 46306907863).
- [x] Pass level1 full replay with equal sparse raw index and BMP captures (643f3f2, run 46306907863).
- [x] Extend strict GPU replay coverage to all eight original and existing golden demos; compare deterministic tick/RNG/checksum traces (732e8f1, run 46312076909).
- [x] Verify no recurring whole CPU framebuffer uploads/readbacks; explicit captures and documented asset transfers only (strict replay checks, 732e8f1, run 46312076909).

Exit: exact indexed parity in legacy mode, deterministic real demos, strict GPU rendering and verified transfer invariants. Title run 46300304489 captured 10 frames with zero uploads but crashed before comparison; level1 aborted on ownership violation. Neither is a parity pass.

### Phase 3 — Native drawable resolution (C, P0)

Source: R5; design viewport contract for zoom early.

- [ ] Integrate RenderViewport / drawable_view and Smooth::visual_position with the canonical command stream.
- [ ] Separate original artwork grid, logical world and physical drawable; exclude letterbox.
- [ ] Extend command geometry without double-applying Screen::k; retain selectable integer parity mode.
- [ ] Render directly into native indexed targets at 1080p, 1440p, 4K where supported; test high-DPI, widescreen and letterbox.
- [x] Port native indexed oracle and geometry fixtures (732e8f1, run 46312076909 synthetic/desktop/GLES step).

Exit: direct native-resolution rasterization, not enlarged 640x400 CPU/GPU framebuffer.

### Phase 4 — Fractional sprite, camera and terrain motion (C, P0)

Sources: R5/R6, feature/subpixel-scrolling.

- [ ] Keep signed 16.16 positions through camera subtraction and final projection.
- [ ] Integrate fractional sprite/camera motion and independent terrain/background/parallax phases.
- [ ] Preserve special fog/cloud/backdrop/marker offsets, effect order, clipping, tile wrapping and map edges.
- [ ] Verify crisp original texels, stationary stability, unchanged silhouettes, no seams or relative jitter.
- [ ] Test controlled interpolation fractions and varied display cadence; verify real motion smaller than one source texel.

Exit: visible independent sub-texel movement in native drawable pixels, with legacy indexed parity still selectable.

### Phase 5 — UI, configuration and lifecycle (D, P0)

Sources: R7/R8 and feature/web-raf-mission-pacing.

- [ ] Complete HUD, all fonts, menu, title, statistics, FLC, transition and capture paths.
- [ ] Separate world-space and screen-space transforms; preserve raw palette versus gamma-correct screenshot semantics.
- [ ] Implement actual `renderer=cpu|gpu|auto` selection, CLI/browser precedence and evidence; CPU remains default, Node/headless CPU-only.
- [ ] Test resize, fullscreen and repeated mode transitions; restore context and rebuild assets safely at frame boundaries, invalidating stale generations.
- [ ] Strict GPU fails explicitly on unsupported/unavailable GL; auto fallback only with valid state or complete rebuild at safe boundaries.
- [ ] Integrate browser RAF pacing only after auditing Eem queue guard, without double refresh waiting or changes to event-to-tick assignment.
- [ ] Exercise title → mission → menu and screenshots on real desktop and browser contexts.

Exit: full game/UI lifecycle works on supported GL/GLES/WebGL contexts, with safe recovery and strict failure.

### Phase 6 — Performance and actual tracing (E, P1)

Sources: R9/R10.

- [x] Add bounded scene caches for solid mask, LUT, glyph and selected static copy source; clipped scratch copies and framebuffer transfer counters.
- [ ] Integrate actual atlas pages, allocation/eviction, pinning, asset revision and context generation handling.
- [ ] Implement ordered compatible batches with barriers for dependent effects; compare optimized/unoptimized index output.
- [ ] Reduce repeated CPU packing, dynamic uploads and temporary textures; profile clipped scratch and LUT cache rather than assume speedup.
- [ ] Wire real renderer trace adapter and per-frame draw/transfer/cache/memory/timing metrics (multiple frames per simulation tick).
- [ ] Benchmark representative hardware with repeatable scenes, median/p95/p99, memory bounds and no meaningful scale-1 regression; show improvement at higher supported scales.

Exit: exact parity under optimization, bounded memory and measured real hardware improvement; Mesa correctness is not hardware performance evidence.

### Phase 7 — Active prediction (F, P1)

Primary donor: cpuIntegration @ 7bc2d64 (see current reuse map); feature/active-prediction is historical provenance.

- [ ] Integrate detached Myship::predict_visual movement state and non-consuming Vkey live input into existing Smooth.
- [ ] Preserve interpolation/extrapolation/active prediction modes and at most one-tick forecast horizon.
- [ ] Keep camera and ship coherent; snap baseline/correction without speculative gameplay effects.
- [ ] Disable prediction for demo/network/pause/menu/focus loss/shake/unusual modes/controller until validated.
- [ ] Measure endpoint error and visual latency at matching timestamps; verify unchanged tick input, RNG and checksums.

Exit: improved visual response with unchanged authoritative simulation.

### Phase 8 — Zoom-out 100–150% (G, P1)

Primary donor: cpuIntegration @ 7bc2d64 (see current reuse map); docs/zoom-out-plan is historical provenance.

- [ ] Extend RenderViewport with zoom; 100% reference parity, 150% world extent in both axes (480x300 vs 320x200).
- [ ] Implement read-only expanded gather and terrain rendering, fog/night coverage and map-edge handling.
- [ ] Keep HUD screen-space, world markers and inverse input mapping correct.
- [ ] Do not expand simulation activation, collision, AI or RNG; document dormant-object pop-in or cap viewport.
- [ ] Test continuous supported zoom, widescreen, mixed multiplayer zoom values and identical checksums.

Exit: expanded view without gameplay changes; target stays at physical drawable size.

### Phase 9 — Optional RGB reconstruction (H, P2)

- [ ] Evaluate finer-grid sampling from feature/subpixel-scrolling using the canonical command stream.
- [ ] Reconstruct resolved RGB only, never interpolate palette indices; retain ordered indexed effects and crisp native mode.
- [ ] Measure image quality, latency and cost before exposing an option.

Exit: optional quality enhancement with measured benefit; skipping this phase does not block native rendering acceptance.

### Phase 10 — Final acceptance (I, P0/P1)

- [ ] Run unchanged CPU title/sprite/data goldens and all original/golden demos on Windows, Linux, macOS and Node/WASM.
- [ ] Verify actual strict GPU on supported desktop GL/GLES and browser WebGL (Chrome, Firefox, Safari; supported JSPI/Asyncify paths).
- [ ] Verify scale, smooth modes, widescreen, fill, resize, fullscreen, screenshot semantics and long-running/repeated mode stability.
- [ ] Verify LAN/relay multiplayer and tick-assigned inputs at zero/30/60/120/144/240 FPS and irregular cadence; unchanged RNG, builder activation and checksums.
- [ ] Verify prediction/zoom gates and native visual oracles; record any platform limitations.
- [ ] Record repeatable physical GPU benchmarks, frame pacing and latency, median/p95/p99, transfers, cache/memory and driver details per protocol below.
- [ ] Confirm all mandatory acceptance criteria, document results/configuration and assess readiness for merge; do not merge to main without explicit direction.

Exit: mandatory acceptance matrix passes, zero hidden strict fallback, no concealed regression or unsupported performance claim.

### Immediate execution rules

Start with P0-1/P0-2 in the current CPU sibling audit: obtain current build and regression evidence, fix actual failures, then port missing shared correctness changes and fixtures before further production activation. Do not create parallel renderers or more isolated production diagnostics. While CI runs, prepare independent pure viewport math, prediction fixtures or atlas allocator work if it does not disturb the parity path; production activation follows gate order. Each implementation change must be small, committed to this branch, accompanied by relevant test evidence (or explicitly unverified), and recorded in the current checkpoint. CI polling alone is not implementation progress.

## Source selection and overlap

## Branch inventory and disposition

Ahead counts are from the audit baseline, not unimported functionality. Recheck branch tips before extraction. See pinned references below.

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

### Source pins (audit provenance)

| Branch | Pinned tip |
|---|---|
| [gpuConversion1](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion1) — R1: GPU prototype and strict tests | [302843b](https://github.com/mrazmichal/firefight-smooth-mod/commit/302843b149335211770b32a716d971d2afa9491f) |
| [gpuConversion2](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion2) — R2: Render API and surfaces | [a1bad7e](https://github.com/mrazmichal/firefight-smooth-mod/commit/a1bad7e9e31d3005d0126a1e4c3a662a3bc97c08) |
| [gpuConversion3](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion3) — R3: Sprite assets | [2fbeaff](https://github.com/mrazmichal/firefight-smooth-mod/commit/2fbeaffa8cf20f3b5e0e567b747f32c9510da7b7) |
| [gpuConversion4](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion4) — R4: Primitives and effects | [0c39d62](https://github.com/mrazmichal/firefight-smooth-mod/commit/0c39d627af01d0e607d1728c50f0a5c2478360e8) |
| [gpuConversion5](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion5) — R5: Native smooth rendering | [4c782b9](https://github.com/mrazmichal/firefight-smooth-mod/commit/4c782b9fe52113734bc03eaa8597aaf6c79a8bbf) |
| [gpuConversion6](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion6) — R6: Terrain and parallax | [fbb7ce3](https://github.com/mrazmichal/firefight-smooth-mod/commit/fbb7ce34bb6a04eab13ead67dfbec9ab55ce071d) |
| [gpuConversion7](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion7) — R7: UI, fonts, FLC, capture | [10154d9](https://github.com/mrazmichal/firefight-smooth-mod/commit/10154d9ed43951a2b6e08e34ff1f61f1cda0cbb4) |
| [gpuConversion8](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion8) — R8: Configuration and lifecycle | [69e1d64](https://github.com/mrazmichal/firefight-smooth-mod/commit/69e1d64c2aaa4a55b879f6baf263c6f46fd9f59d) |
| [gpuConversion9](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion9) — R9: Performance | [5003c5b](https://github.com/mrazmichal/firefight-smooth-mod/commit/5003c5be5af9ecd536989a9d64cc4fb3e3664fb0) |
| [gpuConversion10](https://github.com/mrazmichal/firefight-smooth-mod/tree/gpuConversion10) — R10: Regression and benchmarks | [fa1cabe](https://github.com/mrazmichal/firefight-smooth-mod/commit/fa1cabe58af5dfbd1005af3eef32721545b0e05f) |
| [feature/subpixel-scrolling](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/subpixel-scrolling) | [56968ab](https://github.com/mrazmichal/firefight-smooth-mod/commit/56968ab549dc66e76fbfe676dd455c773ef1e4f2) |
| [feature/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/active-prediction) | [3f6499a](https://github.com/mrazmichal/firefight-smooth-mod/commit/3f6499a448f7ba801ddcf9858cc30b484620bbe5) |
| [experimental/active-prediction](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/active-prediction) | [96053ca](https://github.com/mrazmichal/firefight-smooth-mod/commit/96053ca68833277e963bc42cb3d33577f344dac2) |
| [docs/zoom-out-plan](https://github.com/mrazmichal/firefight-smooth-mod/tree/docs/zoom-out-plan) | [a4e10b3](https://github.com/mrazmichal/firefight-smooth-mod/commit/a4e10b3b26751012431407f16eaadd297851c17b) |
| [experimental/mission-render-separation](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/mission-render-separation) | [4d097dd](https://github.com/mrazmichal/firefight-smooth-mod/commit/4d097dd2cfccf3e6e457740fa0c66454742c12db) |
| [feature/web-raf-mission-pacing](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/web-raf-mission-pacing) | [b08a543](https://github.com/mrazmichal/firefight-smooth-mod/commit/b08a5431d62f06dc4ff611c52fc48e0b0319346f) |
| [smooth-scrolling-timing](https://github.com/mrazmichal/firefight-smooth-mod/tree/smooth-scrolling-timing) | [39f2e24](https://github.com/mrazmichal/firefight-smooth-mod/commit/39f2e24082d073ef50a8d6a4a08ca9e94db5c546) |
| [subpixel-rendering](https://github.com/mrazmichal/firefight-smooth-mod/tree/subpixel-rendering) | [07116d6](https://github.com/mrazmichal/firefight-smooth-mod/commit/07116d68465e49fb74fb082d25d6179e9df0a616) |
| [widescreen-support](https://github.com/mrazmichal/firefight-smooth-mod/tree/widescreen-support) | [b1290df](https://github.com/mrazmichal/firefight-smooth-mod/commit/b1290dfc9d61d9a22d36445c81c64e5c346990ef) |
| [combined](https://github.com/mrazmichal/firefight-smooth-mod/tree/combined) | [5217c0f](https://github.com/mrazmichal/firefight-smooth-mod/commit/5217c0fc4af445152c49b6f50a9c1fc3fbf9b04f) |

## Exact legacy semantics and source observations

| Mode | Output at a covered pixel | Implementation |
|---|---|---|
| 0 sprite | src | direct indexed write |
| 1 shape | constant | direct write |
| 2 tool | tool[src] | 256x1 R8UI LUT |
| 3 shtool | tool[dst] | read previous destination |
| 4 shcopy | index from specified backing surface/offset | source snapshot if aliased |
| 5 tr70 | tsp[src*256+dst] | 256x256 R8UI LUT, x=dst,y=src |
| 6 tr30 | tsp[dst*256+src] | same LUT, x=src,y=dst |
| 7 coll | ordered collision scan | unchanged CPU walker |

Use original generated LUT bytes (including palette/gamma-dependent versions if relevant); no approximation with ordinary alpha blending. For mode 3/5/6, copy previous destination to a distinct scratch texture, then sample scratch while writing destination. Start with full copy for correctness if necessary; optimize to clipped dirty region with coordinate offset. Alternatively maintain ping-pong targets, but copy unchanged regions or maintain validity before swap. Never sample an attachment currently being written. For shcopy, audit original pointer-offset semantics and overlapping source/destination order; snapshot is correct only where equivalent to legacy behavior. Keep unsupported alias cases CPU until tested. Texture barrier, framebuffer fetch, compute or image load/store are not portable baseline solutions. Batching dependent effects is legal only if their read/write regions do not interfere; overlapping effects must observe preceding results. Benchmark copy bandwidth and draw-call count before optimizing.

See [render/gameplay extraction checklist](render-gameplay-extraction.md) for builder, lightning, fog, radar, weapon flash, RNG and direct-write audit. Keep those details as reference; do not revive an independent mission scheduler.

CI repair: 6699a88 workflow failed before build (run 46324114097): malformed replacement expanded regex dollar/apostrophe into duplicated workflow tail. Restore workflow from f6ac5c2 and reapply optimization matrix using literal replacements. Verify single analysis/artifact step and complete regex quoting by source inspection. Actual CI execution remains pending; prediction integration deferred until verification path is restored.

## Configuration (target, not all implemented)

renderer=cpu|gpu|auto; strict mode requires actual GPU rasterization (gl=0, headless and Node cannot satisfy it). Preserve existing smooth=0|1|2 and input semantics. presentation=0 interpolation / 1 extrapolation / 2 active prediction. sampling=native|subpixel is proposed; zoom=100..150 denotes world extent percentage. CLI/browser precedence per R8; do not advertise unimplemented flags. CPU fallback only at a safe boundary with authoritative state or complete rebuild, never in strict mode. Keep simulation scheduler single-threaded initially. Browser RAF patch only after checking current Eem queue guard; timed single-player, no pause/menu/network. Hidden-tab wait must have safe cancellation if ffRafLoop ever enabled.

## Verification and acceptance

- Existing headless CPU title hash checks and original/golden demos remain unchanged on Windows, Linux, macOS, Node/WASM. Do not regenerate hashes to conceal a regression.
- GPU-specific test context, strict GPU selection, compare raw indexed readbacks against CPU reference at identical ticks/settings; compare final RGBA separately (palette, gamma and scaling). Existing headless tests alone do not exercise GPU.
- Unit fixtures: RLE literal/fill/empty/skips, index zero coverage, edge clipping, vertical mirror, scaled blocks, atlas invalidation, nested views, copy overlap, LUT 256x256, palette changes, fonts and clears. Test dependent effects in sequence and crossing views.
- Rendered demos at fixed frame points, original and golden; all eight original demos retain deterministic sync, and existing golden demos too. Verify tick/checksum traces with CPU/GPU settings and render cadence variations.
- Test smooth modes, widescreen, scale values, fill, resize, fullscreen, screenshot/downscale invariance where applicable, menus and gameplay. Browser Chrome/Firefox/Safari where supported (JSPI/Asyncify), desktop Windows/Linux/macOS on actual GL contexts; test context loss and fallback. Node remains CPU reference.
- Multiplayer LAN/relay desktop and browser combinations as supported: identical simulation/checksum, no extra tick or input delay introduced by render changes.
- Full GPU gameplay path has zero recurring whole CPU framebuffer uploads or readbacks; instrumentation verifies this, with explicit screenshot/debug exceptions and documented dynamic asset uploads.
- High-resolution smooth mode: at a fixed camera, a sprite moving less than one source texel must visibly advance across multiple drawable-pixel positions where resolution permits; repeat for camera, terrain and parallax. Verify crisp texels, unchanged palette and silhouettes, no tile seams or relative jitter, and consistent motion at different display refresh rates. Compare at equal simulation states and controlled interpolation fractions; intentional visual differences from parity are not regressions. Verify stationary sprites remain stable and legacy parity remains selectable.
- Record benchmark comparison and known limitations; only then consider renderer=auto default.

Additional presentation gates: same tick-assigned inputs at zero/30/60/120/144/240 FPS and irregular cadence; per-tick RNG/checksum and builder activation traces; prediction errors at same timestamp, disabled in demos/network/pause/menu/focus loss/shake/unusual modes/controller until validated; no speculative events. Zoom 100 parity and 150 expanded read-only scene, no extra activation, compare HUD, edges and input mapping. Context loss and restore, GL unavailable strict failure, capture paths preserve raw vs gamma palette.

Run configured checkout:
```sh
cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GLES_TEST=ON
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug -R 'gpu_|render_surface|renderer_' --output-on-failure
ctest --preset linux-gcc-debug --output-on-failure
```
Use supported context/Xvfb for strict GL; Mesa proves correctness, not physical GPU performance. Repeat supported platform presets and browser smoke. Existing CPU reference tests must stay unchanged.

### Benchmark protocol

At base 640x400, scale 2 = 1280x800 (4x pixels), scale 3 = 1920x1200 (9x), scale 4 = 2560x1600 (16x). Widescreen adds width. These ratios are not measured CPU cost. Scale availability and auto scale must be verified against runtime. Moving rasterization reduces CPU pixel work, not GPU fill/copy cost. Two R8UI 2560x1600 surfaces alone are about 7.8 MiB excluding atlas, LUT, scratch and driver overhead.

Use same recorded scene/input, executable configuration, hardware, viewport, scale, smooth settings and warmup; separate loading from steady state. Compare CPU+GL vs GPU+GL; also SDL baseline if useful. Repeat at least 3 runs, record median and p95/p99 frame times, CPU render time, simulation time, present/vsync time, GPU time where supported, atlas misses, draw calls, uploaded/readback/copied bytes, memory and dropped frames. Test vsync-off throughput only if supported and separate from normal frame pacing; browser rAF/vsync may cap FPS. GPU timers async (WebGL EXT_disjoint_timer_query_webgl2 if present, discard disjoint samples), no glFinish in normal rendering. CPU elapsed submission time is not GPU time. Include static title, busy mission, effect-heavy scene, scrolling/widescreen and multiple scales. Store results and hardware/browser/driver details in docs. Energy savings require actual measurement.

Aspirational 240 Hz (4.17 ms/frame), 4K/8K are not promises. Set measurable release thresholds after baseline, including no meaningful regression at scale 1 and clear improvement at higher supported scales on target hardware; report tradeoffs on integrated GPUs and browsers. Independent render resolution and fractional positions are required within this project after the parity slice; prototype them in P2 and integrate in P5.

## Coordination

Core owns 1sp_render.h/.cpp, 1sp_scr1.cpp and 1sp_gl.cpp; Motion owns Smooth/world/view transforms; UI owns font/capture; Lifecycle owns config/RAF; PredictionZoom prepares detached state and viewport helpers; Performance owns independent allocator/tests/traces. Integrator coordinates 1sp_vdrv.cpp, neutral.cpp and CMakeLists.txt. Agree on contracts before parallel work. Extract logical patches rather than blind merges; do not replace newer simulation files wholesale.

## Historical evidence

All previous plans and reports are preserved at immutable commit c83ae5d. See [documentation index](README.md#historical-material) for direct links. Their older status/checklists do not override this plan.
