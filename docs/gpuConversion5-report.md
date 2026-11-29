# GPU Conversion 5 — R5 progress report

Status: opt-in live gameplay sprite diagnostic implemented; full scene integration and GPU verification outstanding. Not acceptance-ready.

## Coordinate spaces

- Simulation and Smooth snapshots: signed 16.16 world units; simulation remains authoritative.
- Original hires artwork: two texels per world unit.
- Legacy picture: 2K integer pixels per world unit, with existing fine origin and widescreen offsets.
- Native scene: physical drawable pixels inside the existing aspect-correct destination rectangle. The scene-local origin excludes letterbox margins; final presentation adds them. Scale independently by destination width/visible world width and destination height/visible world height (including intentional 4:3 stretch).
- Window/input: retain existing VD_sdl layout and high-DPI conversion, including the central stock 320-unit mouse range.

## Implemented

Smooth::visual_position exposes resolved object and camera 16.16 coordinates while a Smooth frame is active, excluding screen-space objects. It shares position resolution with the existing CPU shift path; no timing, simulation, or settings changes are intended. Callers must exclude HUD plane 9 and respect the original sprite anchor, view offsets and clipping. Existing stationary-object rounding is retained for CPU parity; native projection does not apply it.

ff_gpu::drawable_view constructs a scene-local transform from the existing drawable destination size and visible world extent. ViewTransform subtracts fixed-point coordinates before converting to double and multiplying; only the final GPU interface needs float. Never multiply by Screen::k again.

## Remaining rounding audit

Smooth::blended quantizes to 16.16, retained deliberately. screen_pixels, to_pixels, to_pixels_up, calculate_object_shift, VisualEntry, plane_pixels, plane_origin, prepared_plane and parallax_fine retain legacy integer semantics. parallax_delta is already unrounded. Screen::origin, set_fine and uniput calculate integer anchors; sprite phase bounds are artwork texels and should remain exact. Terrain and HUD require separate integration.

## Integration requirements

The existing GL prototype supports R8UI scene allocation and floating sprite quads. The temporary gameplay connection described below exercises this path. Use existing VD_sdl::layout to choose target dimensions; native mode should allocate dst.w by dst.h and present 1:1 into dst, with no sharp-bilinear filtering on the native scene. Keep legacy CPU/GL presentation as the default and parity reference. Handle resize, allocation failure and context loss. Use bounded real RLE data with coverage, palette indices, original phase anchors, clipping and painter order. Do not overlay duplicate sprites on the CPU framebuffer and call that parity. Surface ownership, terrain and sprite integration remain separate parallel work; the isolated opt-in gameplay pass below is not a substitute for the final integrated renderer.

## Tests and visual results

Expanded gpu_geometry_test.cpp with 1080p/1440p/4K projection cases, stationary coordinates, moving camera, common translation and noninteger scaling. These mathematical checks passed in a standalone GCC C++17 build with -Wall -Wextra -Werror -pedantic. The copied source blobs matched the committed Git blob hashes ba187d9b6e8f267b3051d7155b49b181844b7403 and 6aeb8648922a4f778904ec8a9cb1b7b955cfb2cc. Full local git checkout remains blocked by DNS resolution of github.com, and SDL development headers are unavailable locally. GitHub connector writes succeeded and branch pushes trigger CI. No actual gameplay demo, screenshot, native GPU raster test or determinism replay was verified. Do not claim R5 completion.

At a 200-world-unit viewport height, one source texel spans 2.7, 3.6 or 5.4 drawable pixels at 1080p, 1440p or 2160p respectively. A quarter texel projects to 0.675, 0.9 or 1.35 drawable pixels. These are calculated displacements, not observed raster results. Physical pixel-center sampling can still quantize visible movement and noninteger scale can vary texel widths.

## Outstanding acceptance gates

Replace temporary diagnostic with complete native/parity scene selection and real sprite draw dispatch; execute strict indexed FBO tests at native dimensions; verify crisp coverage/palette and stationary/relative stability with captured gameplay frames; verify layout/input mapping; run original and golden demos and multiplayer checks. Keep CPU defaults and simulation unchanged. No merge performed.

## Temporary gameplay diagnostic

Run a timed original demo with the GL path, for example:

```sh
firefight --demo level1 gl=1 smooth=2 scale=1 fill=1 gpu_fractional_demo=1
```

Do not use --fast for the interpolation demonstration. For legacy comparison omit gpu_fractional_demo or set it to 0. For interactive missions omit --demo. A successful native frame logs "R5 native sprites diagnostic WxH: active"; a GL failure logs fallback. The actual size is the existing letterboxed drawable rectangle, not necessarily the entire monitor. No settings default is changed.

Game::render_frame brackets the temporary capture. View::run scopes opaque world-object drawing calls to a read-only Smooth visual position (excludes plane 9, screen-space objects and shadow calls). Screen::uniput retains its normal CPU draw and, only inside an eligible diagnostic scope, uses the existing bounded-row visual walker with k=1 to capture original indices and coverage separately into temporary buffers. Covered index zero remains visible. Original artwork phase bounds, vertical mirror and draw order of captured opaque calls are retained. The native pass uses relative fixed-point position before rounding plus original integer draw anchor offsets and widescreen base offset. No double application of Screen::k. The pass allocates dst.w x dst.h, draws original texels using the existing integer shader, and resolves directly into the existing viewport with no sharp-bilinear step. The input rectangle is unchanged. The legacy framebuffer remains valid for fallback, and is uploaded only if the diagnostic is not presented. Temporary textures are freed after each draw.

This is a sprites-only diagnostic from a live mission, not a visually complete playable renderer: terrain, background, shadows, translucency, tool modes, HUD, menus, fades and nested views are omitted; menu, pause and fade frames explicitly use compatibility rendering. It uses a palette-index-zero clear rather than compositing against a legacy background. Capture is restricted to root hires screen and the original fine origin, non-upside-down display, active Smooth frames, max 512 sprites and 2 million captured texels per frame (1024 per dimension). Exceeding those caps drops further diagnostic captures. It does not add artificial movement. To observe sub-texel travel, choose a real moving world object or scrolling camera and compare successive timed native frames against parity. Existing screenshots still save CPU frames, not diagnostic pixels. No claim that the actual gameplay demo has run.

Integration should replace this adapter with ordered visual commands, stable asset identity/revisions, original view clipping, GPU-owned scene and terrain integration. Current per-draw scratch decode/upload is intentionally temporary. CPU simulation and timing calls are unchanged by design, not proven by replay.

## Added GPU regression cases

gpu_gl_test adds pixel-center RGB oracle comparisons for fractional origins at a 3.5-pixel texel scale, with repeated stationary frames and common camera/object translation. It also allocates 1920x1080, 2560x1440 and 3840x2160 R8UI targets, reads small raw integer regions, and compares them against a CPU pixel-center oracle for quarter-texel movement. Those tests require a working GL context and are not yet run here. CI results and actual visual captures remain separate gates.

## Automated timed gameplay gate

The base workflow contained a malformed strict GPU ctest command and duplicate browser/build-log steps. The branch repairs those steps and adds a Linux GCC Mesa/Xvfb timed gameplay gate scoped to gpuConversion5. With FF_GPU_GL_TEST=ON, gpu_fractional_gameplay runs the complete original level1 recording at smooth=2, requires a successful native diagnostic log, rejects reported GL failures, and requires replay completion in sync. This verifies activation and one replay if it passes; it is not a pixel-motion measurement or proof of multiplayer determinism. The strict gpu_gl test separately verifies native indexed raster motion. Pause, menu and fade frames now explicitly use legacy presentation. CI was queued at the time of this update; no successful run has been observed.
