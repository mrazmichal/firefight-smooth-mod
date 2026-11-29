# GPU Conversion 7 — UI, fonts, video and capture

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8. This is an isolated R7 slice, not full live GPU migration.

## Implemented
- Indexed glyph masks use the exact existing generated font routines, padded to 8x8; no generated tables changed. The Screen::putstr hook runs after legacy color parsing and whole-cell clipping. Default null hook leaves the CPU path unchanged.
- GL glyph cache is bounded to 512 textures (32 Ki texels / 64 KiB RG8UI payload), keyed by font family and byte code, with coverage comparison and context teardown. The ink is separate from the mask, including opaque index zero.
- Solid UI rectangles and clipped glyphs reuse indexed shape mode. The temporary adapter currently inherits prototype shape-mode LUT/scratch allocation overhead.
- Explicit top-left indexed upload of a bounded rectangle, including padded input stride, for CPU-decoded video or static assets. One upload per call; no automatic full-frame upload.
- Explicit indexed capture of an arbitrary in-bounds rectangle, including padded destination stride. No readback in normal rendering; readback is synchronous and only on caller request.

## Audit and remaining CPU paths
- 1sp_font.cpp: direct pixel writers; 1sp_scr2.cpp: text parsing, origin, clip and direct address arithmetic, Screen::capture indexed BMP writer. Existing capture remains CPU-only; the new raw capture helper is not yet connected to either BMP path.
- print.cpp: TSPRITE uses shape/put with tool LUTs for shadow and ink; TFONT delegates to Screen::print. menu.cpp uses tool rectangle and title sprite animations. game.cpp FPS/timer/messages/progress, my.cpp weapon/status/inventory and msg.cpp mission text use those same paths. They require the generic Screen primitive and sprite dispatch integration.
- 1sp_flic.cpp get_frame decodes delta, BRUN, clear, literal copies and palette chunks into caller-owned CPU buffers. Keep decoder state authoritative, including prior-frame pixels and palette. Upload only the final decoded frame region when it changes. Do not upload palette indices as RGB. No live FLC caller migrated yet.
- 1sp_vdrv.cpp present currently uploads CPU screen, dump_frame reads CPU screen and applies gamma/ARGB; legacy capture in scr2 uses its own raw palette conversion. These are distinct capture semantics. Do not replace either with stale backing bytes.
- Title/menu/mission transitions, shared screen backing/aliases and input/navigation remain on existing CPU paths. No ownership or lifecycle architecture duplicated.

## Integration
1. Surface owner installs ff_gpu::ui_glyph_sink (1sp_gpu_ui_adapter.h) on render thread. Resolve the Screen view to root scene origin and clipping, preserve legacy whole-cell rejection; translate local pixel x/y and pixel scale to the GL glyph call. The hook is temporary and must be replaced by typed ordered commands; it currently still computes legacy CPU pointer offsets in putstr, so it is not safe for a null backing pointer. Do not enable until ownership integration removes that assumption. Callback must synchronously consume mask bytes and return true for GPU-owned glyphs. On backend failure drop/rebuild frame or fail; do not silently fall back to stale CPU pixels.
2. Generic Screen rectangle/plot/put/shape/copy dispatch migrates most HUD and menu operations. For solid rect use vd_gl_ui_rect; tool rectangle requires destination LUT semantics. Clip to the root target before calling. Preserve painter order, shadows and the existing input/timing code.
3. At a safe title/video boundary begin an indexed scene, explicitly upload the decoded visual region, then render overlays in order. Preserve palette changes in original sequence; call vd_gl_palette with the existing gamma-adjusted palette before resolve. Static assets should be cached by asset revision rather than uploaded each frame. Transition only at safe ownership boundaries. Resize recreates scene, not immutable glyph textures; context quit frees both. Context loss recovery belongs to lifecycle agent.
4. Capture only when requested, after preceding draws and before ownership changes; use vd_gl_ui_capture with root coordinates. Snapshot the correct palette at the same boundary and feed existing BMP writers/downscale checks. Do not read collision surfaces from GL.

## Transfer budget
Glyph textures at most 512 uploads per context for immutable fonts (128 bytes each); one 2-byte solid mask. Changed glyph coverage replaces its slot. Video/static region transfer is exactly width*height indexed bytes plus temporary packing; palette transfer remains in existing backend. Capture uses 16 bytes per pixel of GL readback in portable RGBA integer format, reduced to one index byte, row by row. No recurring transfer is introduced by these opt-in helpers. Legacy CPU presentation still uploads whole frames; full GPU gameplay acceptance is not met.

## Tests and verification
Extended existing opt-in gpu_gl test with asymmetric strided video upload, clipped scaled glyph with index-zero ink, cached recolor, solid rectangle and exact raw indexed screenshot plus padding sentinel. Existing CPU goldens unchanged. Tests added but not compiled or executed in this environment. Run gpu_gl on a real strict GL context, existing golden_title/scale title and demo tests, then add actual title/menu/mission screenshots and palette/FLC transitions once ownership and call sites are connected. Browser integer read format and context recreation require validation. No live migration or visual parity claim.

## Follow-up: capture consumers and null backing

Screen::putstr now calculates a CPU address only for an unhandled visible glyph, so a GPU-owned screen with null adr is safe provided the owner handles every glyph. Both legacy screenshot consumers have an optional ownership-aware capture provider (ui_capture_sink). It must return cpu for CPU ownership, gpu after filling the requested top-left indices, or failed for an unsuccessful GPU capture. Screen::capture preserves its raw palette and bottom-up BMP rows; padding is now zeroed instead of copying uninitialized stack bytes. VD_sdl::dump_frame uses its existing gamma-adjusted palette and block downscale verification on the captured indices. The provider is called only when capture is requested/due; it remains unset until the surface owner installs it. For scheduled dumps the owner must map last_screen to the full root frame and ensure its dimensions match the device's width/height. The live presentation path is still CPU-owned. These changes are not compiled or runtime-tested.
