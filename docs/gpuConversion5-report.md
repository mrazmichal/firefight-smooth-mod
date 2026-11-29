# GPU Conversion 5 — R5 progress report

Status: partial implementation; not acceptance-ready.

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

The existing GL prototype already supports R8UI scene allocation and floating sprite quads. It is not connected to gameplay by this change. Use existing VD_sdl::layout to choose target dimensions; native mode should allocate dst.w by dst.h and present 1:1 into dst, with no sharp-bilinear filtering on the native scene. Keep legacy CPU/GL presentation as the default and parity reference. Handle resize, allocation failure and context loss. Use bounded real RLE data with coverage, palette indices, original phase anchors, clipping and painter order. Do not overlay duplicate sprites on the CPU framebuffer and call that parity. Surface ownership, terrain and sprite integration remain separate parallel work; an isolated opt-in gameplay pass is still needed for R5.

## Tests and visual results

Expanded gpu_geometry_test.cpp with 1080p/1440p/4K projection cases, stationary coordinates, moving camera, common translation and noninteger scaling. These are mathematical checks, not GPU readbacks. No build or runtime test was executed: local git clone failed because github.com could not resolve from the execution environment. GitHub connector writes succeeded. No actual gameplay demo, screenshot, native GPU raster test or determinism replay was verified. Do not claim R5 completion.

At a 200-world-unit viewport height, one source texel spans 2.7, 3.6 or 5.4 drawable pixels at 1080p, 1440p or 2160p respectively. A quarter texel projects to 0.675, 0.9 or 1.35 drawable pixels. These are calculated displacements, not observed raster results. Physical pixel-center sampling can still quantize visible movement and noninteger scale can vary texel widths.

## Outstanding acceptance gates

Implement opt-in native/parity mode selection and real sprite draw dispatch, exercise actual indexed FBO at native dimensions, verify crisp coverage/palette and stationary/relative stability with captured frames, preserve layout/input mapping, run original and golden demos and multiplayer checks. Keep CPU defaults and simulation unchanged. No merge performed.
