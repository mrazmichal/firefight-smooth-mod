# GPU Conversion 3 — sprite integration report

Status: implementation checkpoint, **uncompiled and unverified**. Base: feature/gpu-renderer, ac07d8bae4856c70eae36f74dd807ac45a1551e8. No default or dependency changes.

## Asset lifecycle
Lsprite::keep_prepared copies compressed definitions from the builder into a contiguous allocation, removing the original length prefix. Normal phases precede separately generated horizontal mirror definitions; otherwise def[0] and def[1] alias. Sprite::load retains allocation sizes in shared Sprite::Data. gpu_definition_span bounds a definition by the next distinct address in its allocation or the allocation end. This lookup is currently linear in phase count. The existing bounded decoder validates rows and the terminator and separates coverage from index (including index zero).
Sprite copies share Data and RLE allocations. IDs are reserved monotonically for phase/type/mirror slots, revision is shared and incremented before _pconv. Conversion and final release invalidate every reserved texture; assignment and reload release prior ownership. The changed release/assignment behavior needs legacy regression testing. Public writable definition pointers remain an audit risk: only the observed conversion path is instrumented. No claim of exhaustive mutation coverage is made.

## Cache
1sp_gl.cpp owns a 64 MiB individual-texture cache, using the existing RG8UI decoder/cache. Normal GL shutdown clears it before context destruction. vd_gl_asset_abandon discards names without deleting them; browser context-loss notification/recreation is not wired. No implicit eviction; a miss that cannot fit fails the pass. All operations assume the existing owning GL thread, immediate draws and no queued commands.

## Temporary Screen integration
Screen::gpu_sprite_pass_begin/end select one root hires Screen, seed an indexed scene with the existing CPU pixels (row reversal), and commit readback only after all sprite operations succeed. This is a synchronous sprite-only pass; callers must not interleave primitives, aliases, other CPU operations or collision reads of this visual surface. A failing pass must be replayed in its entirety on CPU. Collision dispatch is unchanged; no GPU collision keys. Screen's existing resolved integer coordinates, fine origin, scale, clipping, preselected horizontal definition and vertical mirror are used; negative vertical extent implements the vertical flip. Normal, shape, source/destination tool and transparency modes dispatch to the existing scene functions; shcopy fails the pass. The full target provides clipping; nested views are not supported by this adapter.

Header::header opts into the complete three-sprite title pass (backscreen, titlescreen, copy) with engine switch gpu_sprite_pass=1. Without it, or when no GL context/pass is available, original CPU draw is used. Failed pass is replayed on CPU. This is a real visual asset path but not yet gameplay migration. Each successful pass uploads and reads a full screen, deliberately transitional; not a performance claim. Default is off.

## Files / commit boundaries
- 8523f383: 1sp.h, 1sp_lmai.cpp, 1sp_main.cpp — bounded allocation spans.
- 04ecfab6: same files — IDs, revisions, release reference reset.
- 11805969: 1sp_gl.h/.cpp, 1sp_main.cpp, 1sp_lmai.cpp, 1sp.h — cache and lifecycle.
- 2755c2d9: 1sp_gl.h/.cpp, 1sp_scr1.cpp, 1sp.h — temporary Screen adapter, transfers.
- 62d442bf: source/game/world.cpp — title pass.

## Verification and outstanding work
No local build or runtime test was executed: local Git/network checkout is unavailable; commits were created through GitHub. Existing gpu_rle, gpu_cache, gpu_geometry, gpu_gl, sprite_build, golden_title, scale and demo tests must be run. No actual-asset CPU/GPU reference test is committed yet. Validate strict GPU execution (rather than silent fallback), raw indexed parity of title at identical states, scales 1–4, mirror and fine origins, LUT effects and cache mutation/reload/alias/reuse/context loss. Check integer FBO readback format on desktop and WebGL, GL state restoration, allocation failure and all CPU golden hashes. Verify actual game paths using a dedicated context; headless does not exercise GPU. Full gameplay migration, direct-write audit, browser loss wiring, and actual parity remain outstanding.

## Integration
Reuse shared asset span/key API and cache lifecycle independently. Replace temporary Screen pass with SurfaceStorage and ordered render commands when available; snapshot mutable inputs or flush before invalidation. Use per-view clipping and explicit GPU authority, not recurrent seed/readback. Preserve the CPU walker and collision authority. Migrate measured gameplay sprite-only passes only after auditing aliases and other operations. Do not change defaults until acceptance tests pass. No merge performed.
