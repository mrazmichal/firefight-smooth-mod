# GPU Conversion 8 — renderer configuration and lifecycle

## Scope

Branch gpuConversion8, based on feature/gpu-renderer at ac07d8b. Section 7 / R8.
The current live rasterizer remains CPU-authoritative. This is infrastructure for
the parallel GPU backend, not a claim of completed GPU gameplay.

## Configuration contract

- Default renderer=cpu, gl=1. Saved [Mods] renderer accepts cpu/gpu/auto,
  case-insensitive, with either plain value or the registry str: prefix.
  Existing gl settings use dword:0 or dword:1.
- CLI --renderer VALUE, --renderer=VALUE and engine renderer=VALUE override
  saved settings. Browser ?renderer=VALUE maps to CLI. Legacy engine switches
  use first matching occurrence; avoid duplicate switches.
- --renderer-strict (engine gpu_strict=1; browser renderer-strict=1) requires
  live GPU rasterization. gl=0 disables GPU, with strict mode failing.
  Unknown renderer values fail.
- Headless/Node remain CPU; strict mode cannot succeed there.
- CPU rasterization may use GL palette/scale presentation. A passing integer
  FBO probe does not mean GPU rasterization is active.

## Lifecycle

CPU or probing at initialization; probe checks actual context, indexed scene
shader compilation, R8UI attachment completeness and integer clear. Probe
failure selects CPU or failed in strict mode. Successful probing currently
selects CPU because gameplay backend integration is outstanding.

Context loss increments the generation and abandons GL names without deleting
them in a replacement context. While lost, browser presentation is skipped.
On restoration the video driver rebuilds GL functions, programs, palette,
vertex array and framebuffer texture, then uploads the current CPU-authoritative
frame. Restoration failure is fatal rather than using stale resources.
Video-mode changes free scene and presentation textures and invalidate the
generation. Drawable dimensions are queried each present; zero-sized GL
drawables skip presentation.

No simulation reset is introduced. GPU-only contents cannot be recovered
by uploading a stale CPU buffer. Lifecycle::safe_boundary(false) fails;
safe_boundary(true) permits CPU fallback only when authoritative data exists.

## Backend integration instructions

1. Keep RendererConfig::Lifecycle on the render thread. Replace ready(false)
   only after the real backend has initialized and can render the required passes.
   Update actual-renderer logging and dispatch at the same time.
2. Associate queued commands, surface handles, atlas and LUT caches with a
   resource generation. Invalidate queued work on generation mismatch.
3. On orderly teardown release resources before the context. On loss abandon
   cached handles without GL deletion; rebuild from retained CPU assets.
   SpriteCache::abandon is available for this purpose.
4. Use the actual drawable dimensions when allocating native-resolution targets.
   Recreate targets at a safe frame boundary when dimensions change. Do not
   change simulation scale, input ordering or tick scheduling.
5. For runtime backend failures, drop an incomplete GPU frame and switch only
   at a boundary that rebuilds all required CPU-authoritative surfaces.
   Otherwise fail cleanly. Strict mode must fail in either case.

Desktop CPU presentation allocation/upload/draw failures now attempt SDL window and texture recreation at the presentation boundary. The framebuffer remains CPU-owned; the failed presentation is dropped. Strict mode and GPU-authoritative states reject this path. Browser presentation failures remain fatal because canvas context type switching is not guaranteed. The render-thread generation is exposed by vd_sdl_renderer_generation().

## Verification

Standalone renderer_config_test and renderer_lifecycle_test were reported
passing in the development session using GCC 14.2.0, C++17 and strict warnings.
Additional lifecycle cases added after that run remain unverified. Full engine build, CTest, golden/demo regressions and real GL tests have not
been verified. The GitHub connector allowed remote commits but a complete
local checkout was unavailable.

Suggested verification:
- ctest --preset linux-gcc-debug -R 'renderer_config|renderer_lifecycle'
- Run the full existing CPU regression suite on desktop and Node.
- Configure FF_GPU_GL_TEST=ON and run gpu_gl on an actual GL context.
- Exercise cpu/gpu/auto, gl=0, strict failure, invalid settings and browser URL
  options. Test resize, fullscreen, high DPI, context loss/restoration using
  WEBGL_lose_context in supported browsers.

## Limitations / outstanding work

Live GPU activation, backend cache and generation wiring, native-sized GPU
target recreation, GPU-only frame
rebuild require further integration. Browser restoration is implemented but
unverified on real WebGL contexts. A failed restoration currently terminates
rather than attempting a browser canvas context-type switch. No platform
matrix, performance or deterministic demo acceptance result is claimed.
