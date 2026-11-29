# GPU conversion 4 — implementation report

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8. CPU defaults and collision walker untouched.

## Implemented
Temporary single-scene GL adapter in 1sp_gl.cpp (kept beside private GL state): indexed clear, clipped solid/tool rectangles, checked and unchecked resolved-pixel plots, same-scene opaque/keyed copies, explicit non-overlapping same-scene shcopy, mode 0 dispatch and existing modes 1/2/3/5/6. All dependent draws use a separate integer scratch texture, in submission order. LUT bytes are unmodified; tr70 uses src*256+dst, tr30 dst*256+src.

## Legacy audit and limitations
1sp_scr1.cpp Screen::copy uses top-to-bottom memcpy per row; overlapping bytes within a row are undefined in the current CPU implementation and rejected here. Transparent copy reads live bytes left-to-right, top-to-bottom, skipping the exact integer key. Overlapping same-scene copies snapshot per row or per pixel as required. Op_shcopy in 1sp_asm.cpp reads d[offset+i] in ascending run order, offset=uses-rle.scr_adr. Scaled walker also invokes this operation. Snapshot is not generally equivalent for overlapping masks; such cases are rejected before drawing. The adapter only supports tightly packed same-scene coordinates and in-bounds shcopy; arbitrary backing stride, pointer offsets crossing rows, distinct GPU surfaces and overlapping shcopy require the ownership API or CPU fallback. No live Screen dispatch is added. Checked plot rejects an entire out-of-bounds block; unchecked invalid blocks return failure. Caller resolves view clipping, scale, origin and upside-down coordinates.

## Tests
Extended strict gpu_gl test with all 65,536 input pairs for modes 0/1/2/3/5/6 using injective grayscale palette, plus clipped rectangles, dependent tool effects, transparent alias propagation, opaque alias rejection and nonoverlapping shcopy. Tests are authored but not executed in this session; no compiler, GPU or golden results are claimed. The fixture uses palette-resolved readback, not raw integer readback. Actual legacy walker comparison and scaled/overlapping shcopy tests remain outstanding.

## Integration
Keep CPU authoritative until the caller can prove the adapter supports the entire pass. Return 0 is failure/unsupported, not permission to continue with stale data. Resolve root view coordinates and validate backing identity before using the adapter. Move reusable implementation out of GL translation unit when the shared GL interface is available. Full snapshots and per-pixel copies are correctness-first, not optimized. Run strict gpu_gl on desktop and ES/WebGL, CPU goldens and demos before acceptance. R4 is partial, not an acceptance claim.

## Follow-up: ordered shcopy and raw readback

Added 1sp_gpu_effects.h, a GL-independent bounded RLE span planner retaining the actual legacy traversal: unscaled rows follow definition order (including vertical mirror), literal scaled texels traverse their k rows before the next texel, fill runs traverse the full scaled run row by row. The new vd_gl_scene_shcopy_rle adapter uses signed root-relative byte offsets (including row crossings), prevalidates every covered source address and executes ordered per-pixel snapshots. This supports overlapping same-root shcopy with a tightly packed root; arbitrary stride, separate backing surfaces and clipped nested views with different physical layouts still need ownership integration. The original texture-only shcopy adapter continues to reject overlapping bounds because it cannot recover literal/fill traversal.

Strict GL fixture now reads raw R8UI indices for exhaustive LUT tests and compares shcopy with the actual linked _uniput/_uniput_scaled over positive/negative byte offsets, mirror, scale and clipping. Diagnostic readback is not in live drawing. Local compilation unavailable (GitHub DNS inaccessible, SDL2 development package absent); GitHub Actions is the available verification path. No passing test result is asserted.

## Third pass

Fixed inherited malformed strict GPU CI command (unterminated regex quote and duplicated browser/upload steps), which otherwise prevents the strict test from executing. Added independent immutable indexed texture copies with explicit source dimensions, opaque/keyed semantics and destination clipping; no coverage filtering. This is not yet an independently writable surface/FBO abstraction. Added raw-index regression cases for distinct source clipping and same-root copy traversal (row memcpy for defined opaque cases, live ascending pixel reads for keyed cases). Desktop raw readback uses RED_INTEGER/UNSIGNED_BYTE; ES uses RGBA_INTEGER/UNSIGNED_INT. Latest CI was queued before this commit; no completed run was available.
