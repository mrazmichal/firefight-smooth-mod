# Subpixel scrolling – design and implementation plan

Status: experimental implementation exists; see [implementation checklist and verification](subpixel-scrolling-implementation.md). Production acceptance remains open. Base: main at `42e777ec3926bda469e46b323cccd260aac05c0a`. Branch: `feature/subpixel-scrolling`.

## Goal and scope

Remove the last visible source-pixel jumps in slow camera movement, including diagonal movement and direction changes, at native and scaled output resolutions and 60/120/144/240 Hz where available. Preserve pixel-art character, 30 Hz simulation, game logic, input, demo/network determinism and existing frame scheduling. The target is independent subpixel motion of every visible parallax layer, including their correct relative movement, not a global translation of the flattened image. Fixed HUD and menus must remain stationary. Independent parallax is a mandatory production requirement, not an optional extension. Do not promise physical subpixel motion on an unfiltered native-resolution display: filtered coverage is required there. No extra frame of latency.

## Existing infrastructure (verified on main)

- [Smooth](../source/game/smooth.cpp) and [interface](../source/game/smooth.h): 16.16 camera/object positions, interpolation between ticks, per-plane transforms, cached object shifts, fine drawing origin. The visual camera is already interpolated; do not interpolate it again. Internal scale s = Screen::convert(1,Spr::hires), normally 2 pixels/unit (640x400), or 2K at higher internal resolution.
- Smooth::screen_pixels uses floor((P-C)*s) for moving objects, floor(P*s)-ceil(C*s) for stationary objects; plane_pixels uses ceil(m*C*s), including multiplier 1. Screen::set_fine takes integer pixels, not fractions.
- [Game::render_frame / display_service](../source/game/game.cpp): begin_frame, prepare visual objects/radar, display_service, Display::copy2vga, fps accounting, end_frame. Presentation occurs before end_frame. display_service draws world, debug/messages/FPS, fade, pause/menu, screenshot and demo overlays.
- [World::display](../source/game/world.cpp): View::run plane 0, then interleaved level tiles and View::run for planes 1–8 (or 3–8 at low detail), optionally plane 9. Existing fine-mode gather extends sx/sy by one world unit; widescreen uses Video::wide_extra. This is not yet a padded framebuffer. Tiles use normal, palette-dependent translucency and shadow/tool operations.
- [View::run](../source/game/view.cpp): before-shadow, object and after-shadow order. Smooth::view_object excludes plane >=9 and screen-space objects; Smooth::fine_at separately anchors some markers to a world object. Plane 9 is therefore not automatically all stationary UI. Audit radar ring, target marker, mouse spot and panel individually.
- [GL presenter](../source/engine/1sp/1sp_gl.cpp): indexed texture and palette texture, nearest fetch, RGB sharp filtering (nearest-expanded virtual image then bilinear), shared GLSL 330 / ES 300 code. Existing uniform plumbing and palette handling are reusable.
- [VD_sdl::present](../source/engine/1sp/1sp_vdrv.cpp): upload indexed buffer then layout/draw/swap for GL; SDL path converts palette to ARGB, optionally renders nearest into intermediate fill_texture and scales linearly. Browser presents via existing yield; do not add a swap or wait.
- [Existing tests](../tests): check_frames.cmake, check_input.cmake, check_net.cmake, check_sprites.cmake, demos and golden fixtures. Extend existing test harness rather than replacing it.

## Correct coordinate model

For each axis, use picture-pixel coordinates (not window pixels): c=C_fixed*s/65536, p=P_fixed*s/65536. For a plane with multiplier m, r=ceil(m*c) is the actual integer camera used by the rasterizer; a tile at t is drawn at t-r. Its desired position is t-m*c. Therefore geometry translation d=r-m*c, and **sampling** translation is -d=m*c-r. Example: c=10.25, r=11, d=+0.75; c=-0.25, r=0, d=+0.25. Exact integer c gives zero. Crossing an integer changes r and d in opposite directions; final positions must be continuous. Use the same rounding helper as the rasterizer, including float multipliers and negative values; do not independently approximate the camera or use C++ truncation. Use 64-bit fixed-point for integer multiplier 1 and double where existing parallax requires it. Test both axes and exact boundaries.

Moving objects currently use a different rounding model. Applying a global d to floor(p-c) does not recover p-c; the error can jump relative to ground. For a shared world shift, first make object rasterization use the same camera grid (e.g. floor(p)-r), then translate by d; this retains object-position quantization but eliminates double camera correction. Truly fractional independent object motion requires object/sprite sampling at its own residual or a higher-resolution drawing path. Keep stationary objects ground-aligned; ship, shadows, markers and attachments must share the relevant anchor transform. Do not change simulation positions.

For parallax plane i, d_i=ceil(m_i*c)-m_i*c independently per axis. Never apply the world residual and the full per-plane residual together; if composing after a common shift, apply only the difference. A flattened buffer cannot reconstruct independently moving occluded layers. A global shift is a diagnostic experiment, not proof of a correct production renderer.

## Phase A – investigate and prototype (GL first)

1. Add a pure render-only residual helper in smooth.cpp/h; use the already prepared visual camera and plane rounding, returning a per-frame snapshot in source pixels. Zero if inactive. Expose enough data for numerical tests; avoid exposing mutable simulation state to engine.
2. Pass a small presentation parameter through the existing Video/VD_sdl interfaces (audit 1sp_vide.h/cpp, 1sp_vdrv.cpp, 1sp_gl.h/cpp); capture it at frame preparation, consume it for that presentation only. Never infer camera in the low-level engine. Reset on mission start/end, early return, non-game screen, mode/backend change, camera cut/teleport, loading, menu or invalid snapshot. Pause: freeze the visual transform or disable prototype with documented transition; no stale offset on next unrelated frame.
3. In GLSL introduce a vec2 sampling offset in source pixels, applied once before existing sharp scaling. Conceptually q=(uv*size+sample_offset)*sharp-0.5. Preserve exact old shader result when disabled/zero, including nearest mode. For nonzero offset and sharp<2, explicitly test RGB bilinear or edge-coverage reconstruction rather than merely translating a nearest lookup (which still snaps). Keep indexed texture nearest; interpolate colors after palette lookup. Never linearly filter palette indices.
4. Initial experiment translates the composed picture (including HUD and parallax): opt-in only, explicitly labelled diagnostic. Do not release as finished feature. Measure whether edge filtering is visually worthwhile at 1x, integer and fractional output scales and at different internal resolutions.
5. Correct output scaling comes from layout/drawable size, including high-DPI, aspect ratio, letterboxing and widescreen; a source-pixel offset maps to dst.w/width and dst.h/height. Keep viewport and input coordinate mapping fixed; sample inside it. Do not add CPU full-screen conversion on the GL path.

## Phase B – production composition design gate

Before coding a large rewrite, audit every screen-writing path in World::display, View::run, Smooth::fine_at, Game::display_service and 1sp_scr*/1sp_asm, including direct buffer writes, palette LUT translucency, shadow/tool read-modify-write, snow/fog/clouds, fades, screenshot, radar, menus and input cursor. Document which pass owns which pixels and dependencies on the previous image.

Candidate architectures:
- Shared world pass with common residual and separate fixed overlay: cheapest, valid only if parallax/object error and palette-dependent overlays are resolved. Cannot simply cut plane 9 into an opaque independent texture.
- Independent world/parallax layers or ordered draw commands with GPU sampling/composition: supports different residuals but must preserve draw order, occlusion, shadows, indexed LUT blends and destination-dependent effects. Plain RGBA alpha is not necessarily equivalent. Keep world-space markers anchored; fixed HUD stays at zero offset. An index value must not be assumed to mean transparent: explicit coverage/mask or correct destination-dependent composition is required.
- Higher internal raster resolution using existing scale path: compare as a simpler alternative or complement. It reduces quantization for all layers without splitting palette effects, at increased CPU/memory cost; alone it is not a true fractional final sampling solution.

The preferred production direction is ordered, palette-aware GPU composition on a finer sampling grid, followed by RGB filtering, as specified below. Choose the concrete implementation based on measured prototype quality, parity of legacy composition, memory/CPU/GPU budget and implementation complexity. A shared world translation is a diagnostic only and is not an acceptable final solution. If exact separation is impractical, retain the existing renderer as default and document the tradeoff; no forced visual regression. Do not move only the final flattened image and claim independent parallax correctness. Preserve fade ordering and screenshot semantics (define whether capture is logical framebuffer or final presented image; retain legacy capture by default). Preserve mouse hit tests and fixed UI layout.

## Phase B.1 – independent parallax and palette-aware GPU composition (required)

### Per-layer coordinates and ordering

For each layer i and each axis, obtain the actual multiplier m_i and camera rounding r_i from the existing renderer, not from illustrative parallax values. Use d_i = r_i - m_i*c and source sampling offset -d_i. Keep independent offsets for horizontal/vertical multipliers, animated fog/clouds and other special draws. Preserve the existing ordering of tiles, objects, before/after shadows and effects; a logical plane may contain several ordered batches, including objects with a different transform. Fixed UI uses zero camera offset, world-anchored markers use their anchor transform. Do not flatten independently moving or destination-dependent operations before composition.

### Color model

Preserve the original 256-entry palette and original effect tables (including soft/hard transparency and shadow/tool transforms). Audit the real table generation, indexing order, special cases and palette updates before porting; the expressions below are conceptual, not verified memory layouts.

- Opaque covered sample: destination index becomes source index.
- Uncovered sample: retain destination index.
- Translucent sample: destination index becomes transparencyLUT[source_index][destination_index].
- Shadow/tool sample: destination index becomes shadowLUT[destination_index] (or the corresponding original tool operation).
- Apply every operation in original draw order; a shadow over two differently colored surfaces must transform each underlying index separately.

Upload palette and LUTs as nearest-sampled integer textures (e.g. R8UI/usampler2D where supported by GL 3.3 / ES 3.0); a two-index 256x256 one-byte table uses 64 KiB, a one-index table 256 bytes. Preserve explicit coverage and effect identifiers; never assume an arbitrary palette index means transparency. The existing indexed texture path is a starting point, not yet an ordered compositor. Audit palette/LUT lifetime and update when the original tables change, including fades where relevant.

### Preferred solution: compose indexed samples first, filter RGB last

1. Gather ordered draw commands or equivalent lossless batches with source indices, explicit coverage/effect metadata and independent layer/object transforms. A single flattened index/mask per layer is insufficient if overlapping translucent or shadow operations are lost.
2. For each sample on a finer composition grid, evaluate each layer at its own fractional coordinates using nearest index/coverage sampling. Apply original LUT operations to the current destination index in draw order. The destination is still a valid palette index at each stage.
3. Convert each completed sample index to RGB through the original palette.
4. Reconstruct output pixels from neighboring completed RGB samples (bilinear or sharp/coverage filter, using existing sharp filter as baseline). Never interpolate palette indices, never feed interpolated RGB directly into an indexed LUT, and avoid quantizing filtered RGB back to palette indices between layers. A finite grid approximates continuous coverage: compare 2x and 4x sampling against a reference, and select a grid/filter from measured quality and performance. A final RGB filter is important even at native output resolution.

For example, if two completed neighboring samples have colors A=(40,140,60) and B=(200,180,100), at fractional weight f=0.25 the illustrative RGB output is (80,150,70), not the palette color at an interpolated index. In two axes use four RGB samples with bilinear weights, or the chosen sharp reconstruction. This example is illustrative, not a Firefight palette fixture.

GPU implementation candidates: ordered batches with separate integer render targets and ping-pong for destination-dependent operations (do not read and write the same attached texture in one pass), or a bounded per-sample compositor over an ordered command representation. Ordinary fixed-function alpha blending cannot reproduce arbitrary indexed LUTs exactly. Do not require compute shaders, framebuffer fetch or other features absent from the current GL/WebGL baseline without an explicit fallback. Benchmark bandwidth, pass count, batching, texture memory and GPU time; avoid full-screen ping-pong for every sprite where safe batching or affected-region passes are possible. Independent layers need guard pixels before their sampling. Keep the original software renderer as compatibility/reference path.

### Alternatives and trade-offs

| Method | Color fidelity | Complexity |
| --- | --- | --- |
| RGBA layers with ordinary alpha blending | Approximate; may change legacy shadow/transparency colors | Lower |
| GPU indexed LUT composition | Preserves discrete legacy operations if draw order and coverage are correct | Medium/high |
| Finer-grid indexed LUT composition then RGB reconstruction | Preferred; preserves legacy operations per sample and approximates fractional coverage | Higher GPU work |

A higher-resolution legacy raster path is a useful baseline and fallback, but is not a substitute for the required independently sampled parallax renderer. The global-shift Phase A is optional as an early filtering experiment; production work must not stop there.

### Additional acceptance tests

- Synthetic two-axis parallax scene with distinct multipliers (e.g. 0.25, 0.5, 1 and 1.5), independent integer-boundary crossings, stationary HUD, overlapping opaque/translucent sprites and shadow crossing a two-color background.
- Compare original CPU LUT output against GPU indexed composition on aligned sample grids, including chained translucent effects, overlapping shadows, transparent holes, ordering and palette changes. Exact per-sample index parity is required for equivalent inputs; filtered final RGB need not be palette-quantized.
- Compare fractional frames against a high-resolution software or offline reference of the same ordered operations. Check edge coverage, relative layer velocity, no temporal jumps caused by independent phase changes, and no color halos from uncovered texels.
- Record GPU pass count, memory, CPU/GPU frame times for 1x/2x/4x composition grids and desktop GL/WebGL. No performance or bit-exactness claims before measurements. Keep the feature opt-in until fidelity and performance gates pass.

## Phase C – overscan and backend parity

Provide real guard pixels for all sample footprints (start with >=1 source pixel each side, increase according to chosen filter). Extend actual buffer dimensions, pitch, clipping, origin and level/object gather consistently, not simulation activation bounds. Existing extra gather is useful but insufficient alone. Render outside visible crop where valid, use correct map-edge fill policy, crop to original viewport at presentation. Check all edges/diagonals, widescreen, borders, resize and letterbox; avoid stretched edge texels or black seams. Keep texture allocations reusable, no allocation per frame.

WebGL ES: same shader math, highp, existing browser scheduling, context loss/reset testing. SDL fallback: ARGB filtering after palette conversion, float destination geometry or equivalent padded sampling with fixed clip; respect intermediate sharp texture and avoid double filtering. Validate SDL API availability against the pinned dependency; if equivalent behavior is not possible initially, disable the feature on SDL explicitly rather than silently using an incorrect transform. Headless/--fast must not require GPU resources or change simulation results.

## Configuration and rollout

Proposed [Mods] subpixel=0 (initial default), 1=experimental/then production once approved. Optional command-line override consistent with existing smooth switch; audit actual settings owner (sysset.cpp/main/config paths) before adding it. smooth=0 always disables; smooth=1 uses fine positions at existing frame cadence; smooth=2 uses interpolated frames. No changes to scheduling or simulation tick frequency. Keep a single feature switch and easy A/B comparison. Log active backend and effective feature state. Promote default to 1 only after acceptance; preserve old path bit-identically when disabled. No new dependency needed for GL prototype.

## Tests and acceptance

- Pure numerical tests: positive/negative positions, exact integers, ±1 fixed-point LSB, diagonal motion, reversal, multiple s and m, large coordinates, stationary/moving objects, camera cut. Check d in [0,1) (allow floating tolerance), integer d=0, continuity of tile position t-r+d, no duplicate residual. Verify sampling sign using a synthetic stripe/checkerboard moving 0.25 source pixel per frame.
- Render tests: synthetic 0, .25, .5, .75, 1 phases with palette colors chosen to expose incorrect index interpolation; compare disabled/zero to legacy, test nearest/sharp and native/noninteger/integer output sizes. Add deterministic visual fixtures to check_frames or separate renderer tests; don't overwrite existing golden files to conceal regressions.
- Gameplay visual checks: slow/diagonal/reverse scroll, stationary ground objects, independent moving objects, ship-follow, shadows, target/radar ring, cloud/fog/snow and parallax, low/high detail, fade/menu/pause, screenshot, mission transitions and camera jumps. Fixed HUD coordinates must not vary with camera phase; no visible discontinuity at integer crossing for stationary geometry; no added blur beyond chosen filter footprint. Fractional resting camera can have a static filtered edge; don't snap to an integer merely to make it sharper.
- Output matrix: GL desktop, WebGL, SDL fallback; window/fullscreen, high-DPI, resize, widescreen, 1x/2x/3x/fractional scaling, 60/120/144/240 Hz where hardware allows. No false claim of testing unavailable displays.
- Determinism: run existing demo, input and network regressions, compare simulation checksums/outcomes, frame count and 30 Hz step behavior with subpixel off/on. Headless/--fast unchanged; no new visual-to-simulation writes. Record actual commands and results from CMake/CTest presets when implementing.
- Performance: baseline vs enabled on same scene/resolution/backend, existing draw/convert/present timing plus median/p95/p99 frame time, dropped frames, GPU memory and CPU use; separate vsync wait from work where possible. Suggested prototype target <5% median CPU draw/convert overhead and no measurable extra frame of latency; final budgets subject to measurement. Compare high internal scale alternative. No new per-frame allocations or synchronous GPU readback.
- Acceptance requires passing determinism tests, disabled path parity, stable HUD, correct world/parallax behavior, no edge seams and documented backend limitations. Manual review on real hardware before changing default.

## Proposed commits / checklist

- [ ] Map rounding and draw dependencies; add numerical tests and baseline captures.
- [ ] feat: expose fractional camera raster offset
- [ ] feat: add opt-in GL subpixel presentation prototype
- [ ] test: validate filtering, boundaries, timing and compare internal scaling
- [ ] design gate: audit original LUT layouts, draw dependencies and prototype ordered indexed GPU composition
- [ ] feat: independently sample every parallax layer; compose indexed samples before RGB reconstruction
- [ ] test: verify legacy LUT parity, chained effects and independent fractional layer phases
- [ ] feat: preserve world anchors, parallax and fixed overlays
- [ ] feat: add overscan and supported SDL/WebGL behavior
- [ ] test: verify visual regressions, performance and simulation determinism
- [ ] docs: document settings, known limitations and rollout criteria

## Readiness / open questions

All core ingredients for Phase A are already present: interpolated fine camera, raster scale, per-plane transforms, GL shader, presentation pipeline and tests. No new external library is required. Production is not yet fully specified: exact layer/overlay composition with destination-dependent palette effects, guard-buffer plumbing, actual SDL feature availability, settings integration and hardware performance need implementation-stage verification. These are explicit design gates, not reasons to block the prototype. The original design was based on source inspection. The implementation checklist records current code, tests and outstanding validation. Default behavior is still unchanged.
