# GPU renderer — analysis and implementation plan

Status: selected architecture (variant B), prototype implementation in progress. See section 13 for the remaining roadmap and unverified implementation checkpoint.
This consolidates two design proposals supplied in conversation with a targeted source review. It does not supersede the portability and determinism requirements in [CLAUDE.md](../CLAUDE.md) or [porting-plan.md](porting-plan.md). Coordinate implementation with the existing port phases.

## 0. Primary product goal — high-resolution, grid-independent pixel art

The principal reason for this GPU project is **to render the original Fire Fight pixel art at high display resolution while allowing sprites, terrain and camera motion to move smoothly without snapping to the original artwork's pixel grid**. Hardware acceleration is a means to that end, not the product goal by itself.

Keep original sprite texels, silhouettes, palette and hard-edged pixel-art appearance. Do not replace assets, blur sprites, apply generic smoothing/upscaling filters or introduce artificial detail. A source texel should remain a visibly crisp block, but its position on screen must not be constrained to multiples of that block's size. The physical display still has a pixel grid; the aim is to escape the *legacy artwork grid*, not the physical output grid.

Separate three coordinate spaces: original artwork texels, continuous visual world/camera coordinates (retain the available 16.16 precision), and high-resolution drawable pixels. Interpolate object and camera positions on the CPU using existing Smooth timing, retain fractional relative positions until GPU vertex transformation, and rasterize indexed sprites at the chosen high-resolution target using nearest/texelFetch sampling. Do not round positions to legacy 640x400 pixels or round camera and object independently before subtraction. Preserve parallax, layer alignment, tile seams and intentional original anchoring. HUD may retain pixel-aligned layout independently. At non-integer output scaling, nearest sampling can produce uneven block widths or edge shimmer; evaluate this explicitly rather than hiding it with blur. Render directly at drawable resolution where practical, with an aspect-correct viewport; keep sharp scaling as a compatibility/presentation option. No interpolation of palette indices.

Provide a legacy parity mode for exact comparison and a high-resolution smooth mode for the intended experience. Exact legacy frame hashes apply to parity mode, not to intentionally displaced high-resolution frames. Simulation, collision, replay and multiplayer determinism apply to both modes. Keep parity as an intermediate engineering gate, not the definition of completion.

The high-resolution smooth mode is a required deliverable of this project, not a separate optional follow-up. Validate the visual principle early with a small moving-sprite/camera prototype before investing in the complete backend. Measure native-resolution rendering (including 1440p and 4K where supported), independent render cadence, and smooth camera/object/parallax motion; 8K and 240 Hz remain hardware-dependent stretch goals. A renderer that only accelerates the existing integer-grid image or enlarges a completed low-resolution framebuffer does not meet the primary goal.

## 1. Decision and comparison

Both proposals agree on OpenGL 3.3 core / GLES 3.0 / WebGL 2, an indexed sprite atlas, GPU compositing using the original lookup tables, CPU collision/simulation, software fallback and regression tests. The attached proposal adds explicit terrain, parallax, smooth scrolling, HUD, benchmarks and completion gates; the conversation proposal adds specific integer texture formats, mask semantics, mode-by-mode shader operations and batching. Combine these rather than selecting one wholesale.

| Topic | Attached proposal | Conversation proposal | Decision |
|---|---|---|---|
| Backend | Existing GL | Existing GL | Reuse context, loader, present geometry |
| Boundary | Shared renderer interface | Intercept blitter | Screen-level API with explicit surface ownership |
| Sprites | Indexed atlas | RG8UI index + mask | RG8UI, cache keyed by asset identity and revision |
| Effects | LUT/ping-pong | R8UI + exact LUT indexing | Exact integer compositing with snapshots |
| Terrain / Smooth | Explicit phases | Later improvements | Preserve existing Smooth positions first; optimize terrain separately |
| Configuration | renderer=auto | gpu=1 with gl | renderer=cpu/gpu/auto, default cpu during development; retain gl compatibility |
| Performance | 240 Hz, 4K/8K goals | No measurements | Benchmark first; targets are aspirational |
| Tests | Final phase | Final phase | Gate every phase, not just final integration |

Non-goals: rewrite simulation, replace assets, change collision order, add modern lighting or new interpolation algorithms in first release, introduce Vulkan/WebGPU/SDL3. GPU does not own simulation state.

## 2. Verified source observations and implications

* [1sp_gl.cpp](../source/engine/1sp/1sp_gl.cpp) allocates normalized GL_R8 image and RGBA8 palette; vd_gl_upload uploads the indexed screen each present, palette only as needed. GL calls are loaded through SDL_GL_GetProcAddress. Existing output shader handles palette and sharp scaling.
* [1sp_vdrv.cpp](../source/engine/1sp/1sp_vdrv.cpp): VD_sdl::present uploads screen_buf, calculates the picture rectangle and presents; screenshot logic includes scale-invariance checks. Preserve aspect, fill, mouse mapping and browser yield.
* [1sp_asm.cpp](../source/engine/1sp/1sp_asm.cpp): RLE rows contain skip/count runs, literal or repeated pixels, 0xffff terminator. _uniput and _uniput_scaled are CPU implementations. Mode 7 scan order is simulation-visible; leave it intact. Legacy walker has clipping and zero-run quirks; reference tests, not an idealized decoder, define compatibility.
* [1sp_scr1.cpp](../source/engine/1sp/1sp_scr1.cpp): Screen::put/shape/check route through uniput; plot, rectangle, copy, cls operate directly on adr. Screen::init can create a view sharing a parent's backing memory, stride and offset. GPU surfaces must preserve aliasing. Scale and fine origin are already applied here; do not apply twice. Collision scan on scaled screen is rejected.
* [1sp_scr2.cpp](../source/engine/1sp/1sp_scr2.cpp): text/font path and capture need explicit migration.
* [smooth.cpp](../source/game/smooth.cpp): existing 16.16 positions, floor/ceil conventions, prepared planes, fine origin, parallax and frame pacing already exist. Preserve exact rounding in parity mode and frame scheduling in both modes. For smooth mode, expose fractional visual coordinates before legacy pixel rounding; do not move interpolation state or timing into shaders.
* CLAUDE.md describes original and golden demos, lockstep, headless frame hashes and browser support. Treat these as mandatory regression gates, not evidence that a proposed GPU backend has passed.

This is a targeted audit, not a full inventory of all direct memory access or measured hotspots. Before GPU ownership, search all uses of Screen::adr, screen_buf, row pointers, memcpy/memset, lock/unlock, FLC/video, palette, screenshot/capture, display_service and Display::copy2vga. Classify each read/write and alias, including game terrain and HUD callers. Record file:line, ownership, lifetime, access semantics and migration decision in a follow-up inventory. Do not assume all hires surfaces are visual-only.

## 3. Architecture and ownership

    simulation / collision / Smooth (CPU, unchanged)
              |
    Screen operations and resolved coordinates
              |
    ordered Render API (CPU reference or GL implementation)
              |
    indexed render surfaces + atlas + LUTs (GPU)
              |
    existing palette / sharp scaling / letterbox / swap

Introduce explicit storage role: CPU-only, GPU visual, or transitional synchronized surface. A SurfaceStorage owns backing memory or GL texture/FBO, dimensions, stride (CPU), generation and validity. Screen views reference storage plus origin, bounds and clipping, not independent copied textures. Nested views share root ID and generation; preserve offsets and lifetime across reinit and resize. Collision and other simulation-visible reads always use CPU-authoritative storage; never read GPU collision data. A GPU visual surface may not expose a stale CPU pointer as valid.

At transitional boundaries, flush ordered commands before reads or copies; track CPU/GPU dirty regions and authority, use explicit upload/readback only for known consumers. Do not silently mirror every operation forever. Prefer keeping an entire unsupported screen/pass on CPU early over alternating ownership per sprite. Screenshot/debug readback is allowed on demand; no regular framebuffer readback or upload in final GPU gameplay path. FLC/menu or other transitional uploads must be measured and documented separately.

Define typed commands with destination/source surface and generation, resolved integer positions for parity or fractional visual positions for smooth mode, source rect, clip, mode, mirror, scale, stable sprite ID, tool/LUT version, color and sequence number. Capture immutable parameters at enqueue time: never retain pointers to mutable global rle, tools or temporary Screen objects. Preserve painter order, clear/copy operations and overlapping views. Flush on resource mutation or snapshot state in commands. CPU implementation initially delegates to existing functions; no change in output. Render execution on owning GL thread; no GL calls from headless/Node simulation.

## 4. Indexed sprite atlas and GPU drawing

Decode RLE once per asset/frame/revision into GL_RG8UI (R=palette index, G=coverage 0/1). Skipped runs are transparent; index zero is not intrinsically transparent. Validate lengths, bounds and terminators; test literal/fill, empty rows, clipping and vertical mirror. Original horizontal mirror is ignored by the walker: preserve that behavior for compatibility. Retain source assets for recreation/fallback. Audit _pconv and sprite lifetime/reuse; pointer alone is not a stable cache key. Invalidate on in-place mutations, reload, free and context loss. Use nearest integer texelFetch, no mipmaps or linear filtering on indices. Atlas pages with bounded size, allocation budget, generation handles and eviction only after queued work completes. Query GL_MAX_TEXTURE_SIZE and memory budget; handle oversized assets/surfaces gracefully.

Draw integer-aligned quads using instancing, integer attributes where appropriate, and scissor per view. Batch contiguous compatible commands only; do not sort across overlaps, clears, copies or LUT changes. Preserve original sprite bounds/origin/mirror, screen scale and clipping, including fine offsets. Initial parity target is exact legacy rasterization. The smooth target uses fractional quad origins and high-resolution rasterization with crisp nearest texel selection, not bilinear sprite filtering. CPU still calculates camera and animation selection.

Use GL_R8UI texture attachments for indexed surfaces, GL_RED_INTEGER / GL_UNSIGNED_BYTE uploads, usampler2D and uint fragment output, glClearBufferuiv for indexed clear; disable blending and dithering for indexed writes. Probe FBO completeness and shader support on actual desktop and WebGL contexts, not just advertised version. Handle GL pixel unpack/pack alignment (1), stride and top-left vs GL coordinates. GL loader needs FBO, integer clear, instancing and copy APIs. Keep ES 300 vs desktop 330 shader variants, precision qualifiers where needed.

The existing GL_R8 normalized present shader cannot simply sample R8UI. Add an integer sampling variant (or explicit conversion if required) while retaining legacy R8 upload path. Keep palette lookup, gamma, sharp-bilinear interpolation of *resolved colors*, letterbox and input mapping unchanged. Never interpolate palette indices.

## 5. Exact blitter semantics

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

## 6. Terrain, scrolling and remaining draw paths

First migrate generic Screen operations, then use measured workload to optimize terrain. Inventory actual tile, background and parallax paths; do not assume map format or invent layers. Cache immutable tiles/backgrounds as indexed textures. Existing Smooth prepared plane and object interpolation stay authoritative. Preserve camera rounding in parity mode; expose unrounded relative visual positions and consistent layer transforms for high-resolution smooth mode. If scrolling currently copies a shared surface, use GPU copy with alias-safe semantics, then redraw dirty strips only when equivalent to legacy. Compare static and moving camera, wrap boundaries, parallax, screen edges, scale 1/2/3/4 where supported, widescreen and fine positions. Keep collision map separate.

Migrate rectangle (solid and tool), plot/plotnc, clear, opaque/transparent copy, font glyph masks, HUD, menu and FLC/capture paths. Keep palette changes ordered. A final scene must not depend on a regular full CPU framebuffer upload. Dynamic source textures may still need explicit uploads. Preserve title/mission transitions, pause, resize and input rectangle.

## 7. Settings, fallback and lifecycle

Proposed [Mods] renderer=cpu|gpu|auto, command-line --renderer and browser query parity. During development default cpu, keeping existing gl=0/1 behavior. After acceptance, consider auto as default. CPU means software rasterization, with existing GL or SDL presentation selected by gl. GPU requires GL; if gl=0 explicitly, select CPU and log conflict (do not silently override). auto selects GPU only when compatible; explicit gpu may log and fall back on init failure, with a diagnostic strict mode for tests that must fail rather than hide GPU failure. Headless/Node always CPU unless dedicated GL test harness exists. Preserve smooth, scale, widescreen and fill semantics; do not change defaults in renderer commits.

Context creation, mode switches, resize, destruction, browser context loss: invalidate GPU handles, rebuild atlas/LUT from CPU assets, recreate surfaces and redraw from an engine-defined safe boundary. Do not claim instant fallback from a GPU-only partially rendered frame: if authoritative data cannot be restored, drop the frame and rebuild at a safe boundary or fail cleanly. No simulation reset or change in input/tick order. Log requested/actual renderer, GL version, limits, fallback reason.

## 8. Implementation sequence and exit criteria

Each item is a separate reviewable commit or small series. No feature defaults changed until tests pass.

| Phase | Work | Exit gate |
|---|---|---|
| P0 baseline | Audit direct access/aliases and terrain, add counters and benchmark scripts | reproducible CPU timings; all current tests pass |
| P1 boundary | Surface identity/views and typed render API, CPU adapter only | identical golden hashes and all demos; no GPU dependencies in CPU path |
| P2 vertical slice | GL capability probe, atlas decoder, indexed FBO/present, synthetic test and opt-in opaque sprite/shape/tool on isolated visual surface | exact index comparison, clipping/mirror/mutation tests, desktop + browser smoke, early high-resolution fractional-motion prototype |
| P3 primitives | clear/rect/plot/copy/font and visual ownership; explicit synchronization; migrate one complete pass | CPU/GPU image parity, alias tests, no stale pointers |
| P4 effects | LUTs and scratch copies, all dependent modes, ordering | exhaustive 256x256 LUT results, overlap/clip/copy regression, benchmark |
| P5 gameplay | migrate measured terrain/background/scrolling paths and scene layers, retain Smooth math; implement high-resolution fractional transforms | deterministic demos, parity-mode frame parity, grid-independent scrolling and widescreen tests |
| P6 completion | HUD/menu/title/FLC/capture and remaining visual operations | full GPU gameplay, no periodic whole-frame upload/readback, screenshot parity |
| P7 optimization | contiguous batches, dirty regions, cache budgets, pacing | measured improvement and bounded resources; no regressions |
| P8 rollout | platform matrix, context loss/fallback, docs, decide auto default | acceptance criteria below; main remains untouched until review |

Testing starts at P0, not P8. First implementation PR should be P0/P1 only, or P2 as a tightly scoped opt-in vertical slice after P1. Do not combine this with new smooth algorithms or change legacy CPU code semantics.

## 9. Proposed file layout

Keep new files minimal initially: 1sp_render.h/.cpp (typed surface and operations, CPU adapter); 1sp_gpu.h/.cpp (backend and lifecycle); 1sp_gpu_atlas.cpp (decode/cache). Split 1sp_gpu_batch.cpp, 1sp_gpu_effects.cpp, 1sp_gpu_shaders.h when complexity justifies it. Modify 1sp_scr1.cpp and 1sp_scr2.cpp for dispatch, 1sp_gl.cpp/.h for GL loader and final presentation, 1sp_vdrv.cpp for lifecycle/present/capture, 1sp_vide.cpp for mode integration as needed. Retain 1sp_asm.cpp as reference; update source/CMakeLists.txt as necessary. Add tests under tests/ using current CMake/CTest conventions; document actual test names after inspection. No new external libraries.

## 10. Benchmark protocol

At base 640x400, scale 2 = 1280x800 (4x pixels), scale 3 = 1920x1200 (9x), scale 4 = 2560x1600 (16x). Widescreen adds width. These ratios are not measured CPU cost. Scale availability and auto scale must be verified against runtime. Moving rasterization reduces CPU pixel work, not GPU fill/copy cost. Two R8UI 2560x1600 surfaces alone are about 7.8 MiB excluding atlas, LUT, scratch and driver overhead.

Use same recorded scene/input, executable configuration, hardware, viewport, scale, smooth settings and warmup; separate loading from steady state. Compare CPU+GL vs GPU+GL; also SDL baseline if useful. Repeat at least 3 runs, record median and p95/p99 frame times, CPU render time, simulation time, present/vsync time, GPU time where supported, atlas misses, draw calls, uploaded/readback/copied bytes, memory and dropped frames. Test vsync-off throughput only if supported and separate from normal frame pacing; browser rAF/vsync may cap FPS. GPU timers async (WebGL EXT_disjoint_timer_query_webgl2 if present, discard disjoint samples), no glFinish in normal rendering. CPU elapsed submission time is not GPU time. Include static title, busy mission, effect-heavy scene, scrolling/widescreen and multiple scales. Store results and hardware/browser/driver details in docs. Energy savings require actual measurement.

Aspirational 240 Hz (4.17 ms/frame), 4K/8K are not promises. Set measurable release thresholds after baseline, including no meaningful regression at scale 1 and clear improvement at higher supported scales on target hardware; report tradeoffs on integrated GPUs and browsers. Independent render resolution and fractional positions are required within this project after the parity slice; prototype them in P2 and integrate in P5.

## 11. Acceptance tests

- Existing headless CPU title hash checks and original/golden demos remain unchanged on Windows, Linux, macOS, Node/WASM. Do not regenerate hashes to conceal a regression.
- GPU-specific test context, strict GPU selection, compare raw indexed readbacks against CPU reference at identical ticks/settings; compare final RGBA separately (palette, gamma and scaling). Existing headless tests alone do not exercise GPU.
- Unit fixtures: RLE literal/fill/empty/skips, index zero coverage, edge clipping, vertical mirror, scaled blocks, atlas invalidation, nested views, copy overlap, LUT 256x256, palette changes, fonts and clears. Test dependent effects in sequence and crossing views.
- Rendered demos at fixed frame points, original and golden; all eight original demos retain deterministic sync, and existing golden demos too. Verify tick/checksum traces with CPU/GPU settings and render cadence variations.
- Test smooth modes, widescreen, scale values, fill, resize, fullscreen, screenshot/downscale invariance where applicable, menus and gameplay. Browser Chrome/Firefox/Safari where supported (JSPI/Asyncify), desktop Windows/Linux/macOS on actual GL contexts; test context loss and fallback. Node remains CPU reference.
- Multiplayer LAN/relay desktop and browser combinations as supported: identical simulation/checksum, no extra tick or input delay introduced by render changes.
- Full GPU gameplay path has zero recurring whole CPU framebuffer uploads or readbacks; instrumentation verifies this, with explicit screenshot/debug exceptions and documented dynamic asset uploads.
- High-resolution smooth mode: at a fixed camera, a sprite moving less than one source texel must visibly advance across multiple drawable-pixel positions where resolution permits; repeat for camera, terrain and parallax. Verify crisp texels, unchanged palette and silhouettes, no tile seams or relative jitter, and consistent motion at different display refresh rates. Compare at equal simulation states and controlled interpolation fractions; intentional visual differences from parity are not regressions. Verify stationary sprites remain stable and legacy parity remains selectable.
- Record benchmark comparison and known limitations; only then consider renderer=auto default.

## 12. Open questions and risks

Full direct-access and surface-alias inventory is the largest unknown. Terrain hotspots, exact shcopy overlap behavior, FLC ownership, sprite mutation lifetime and presentation timing need additional tracing. Ping-pong bandwidth can dominate on mobile GPUs, and GL/WebGL integer FBO support and driver behavior require runtime tests. Preserve existing phase ordering with project maintainers. No builds, GPU profiling, hardware tests or complete source audit were performed for this document; the formats, API names and staged settings are engineering proposals, not implemented features. The first deliverable is profiling + ownership audit, then CPU-only abstraction, then a small verified GPU slice.

## 13. Remaining implementation roadmap (checkpoint e54c528)

Variant B is selected. The primary product goal in section 0 is mandatory. Current branch contains unverified prototype code for bounded RLE decoding, fixed-point visual projection, individual RG8UI sprite textures, revision-aware texture cache, R8UI scene target, palette resolve, modes 0/1/2/3/5/6 and an opt-in desktop GL integration test. These components are not yet integrated into live gameplay. No build, runtime or performance result is claimed. P0/P1 remain outstanding despite prototype work having started.

| Order | Remaining work | Exit gate |
|---|---|---|
| R1 | Build current branch; run gpu_rle, gpu_geometry, gpu_cache and opt-in gpu_gl; validate actual GL/ES shaders; add raw indexed readback, asymmetric overlap and fractional-raster tests; benchmark CPU baseline | Verified prototype and reproducible baseline |
| R2 | Complete direct-access/alias and asset lifetime inventory; introduce SurfaceStorage, views, ordered render commands and CPU adapter | Unchanged existing CPU golden tests and demos |
| R3 | Integrate real sprite assets into Screen::put/shape; bounded definition spans, stable IDs/revisions, mutation invalidation, clipping, mirror and origin semantics; migrate one complete visual pass with explicit ownership | Actual game sprites rendered on GPU with strict parity checks |
| R4 | Implement clear/plot/rectangle/copy and remaining effects; audit shcopy pointer offsets and overlap semantics; test all LUT inputs, dependent effects and ordering; keep collision on CPU | Correct visual primitives, no stale CPU pointers |
| R5 | Integrate existing Smooth fixed-point object/camera positions before rounding; native drawable-sized target, viewport/aspect and input mapping; separate legacy parity and smooth modes | Real gameplay sprites move below a source texel at high resolution |
| R6 | Migrate terrain/background/parallax, scrolling and shared-surface copies; preserve wrap, seams and relative motion | Complete GPU gameplay scene; deterministic demos |
| R7 | HUD, fonts, menus, title, FLC, screenshot, palette updates, resize/fullscreen | All visual paths handled or explicit bounded transitional uploads documented |
| R8 | renderer=cpu/gpu/auto and strict test selection, config/CLI/browser parity, context lifecycle, safe fallback | Requested/actual backend logged; no silent test fallback |
| R9 | Packed atlas, contiguous batching, clipped destination snapshots, bounded cache, transfer counters and profiling | No recurring whole CPU framebuffer upload/readback during GPU gameplay; measured high-resolution improvement |
| R10 | Full CPU/GPU regression matrix, all original/golden demos, LAN/relay, desktop/browser, native 1080p/1440p/4K and high-refresh visual tests; document results and limitations | Section 11 acceptance gates met before considering auto default or merging |

Do not equate committed code with verified functionality. Prioritize a real playable vertical slice after R1/R2 rather than adding isolated optimizations. Keep main unchanged pending review. 8K and 240 Hz remain stretch targets; release performance thresholds require measured baseline. The strict test presently checks final RGB from synthetic sprites, not exhaustive index parity or real gameplay. Current effects snapshot the whole GPU target and upload LUT bytes per draw; optimize only after correctness is established.

## Integration handoff

See [GPU renderer integration and presentation roadmap](gpu-integration-plan.md) for source branches, pinned commits, current integration status, implementation gates, and future subpixel, prediction, zoom and frame-pacing work.
