# Render-only zoom-out mod

Status: proposal, not implemented or runtime-validated.

## Goal

Allow the camera to show 50% more world distance along both axes while preserving the original simulation, including AI, physics, collision geometry, object activation, RNG, timing, demo playback and network lockstep. This means a 1.5x viewport extent (2/3 apparent sprite size), not a 50% reduction in sprite size. More already-existing enemies and scenery should be visible; enemies not yet instantiated by the simulation cannot be promised.

Related designs: [render/gameplay extraction](render-gameplay-extraction.md), [mission render separation and prediction](mission-render-separation-and-prediction.md), [smooth scrolling timing](smooth-scrolling-timing-plan.md).

## Existing architecture

- `source/engine/1sp/1sp_vide.cpp`: choose_wide configures screen_sx, Video::wide_extra and Screen::k. Widescreen currently extends the horizontal drawing area while simulation and mouse retain stock dimensions. The current cap is 600 logical units in width; its comment mentions objects showing up to 150 columns outside the stock view.
- `source/engine/1sp/1sp.h`: Screen::base_ox centers the stock layout; Screen::convert uses 2K pixels per logical unit for hires. Collision surfaces retain their original scale.
- `source/game/world.cpp`: World::display gathers static layers through Level::look_at with read-only parameters and draws View layers. World::activate_display_layers and World::get_objects_from_level use stock simulation bounds and must remain unchanged.
- `source/engine/1sp/1sp_lev.cpp`: Level::look_at implements the horizontal gather extension; audit vertical bounds, scratch capacity and clipping.
- `source/game/view.cpp`: View::run draws registered dynamic objects and shadows. View::flush is called during the simulation step in game.cpp.
- `source/game/smooth.cpp`: precise camera/object interpolation and per-plane prepared transforms. Smooth::view_object already distinguishes screen-space objects and plane 9.
- `source/game/neutral.cpp`: background, fog, clouds, weather and screen-wide overlays have existing widescreen-specific drawing paths; audit both axes.
- `source/game/gobj.cpp`, `alien.cpp`: visibility, overscan and lifecycle tests may determine availability of objects. LowColis::create_cworld uses Mp::SX/SY and overscan for collision surfaces.
- `source/game/game.cpp`: Game::display_service draws the world, HUD, fade, menu and screenshot; part of HUD is in world plane 9.
- `source/engine/1sp/1sp_gl.cpp` and SDL video backend: existing palette conversion and final scaling can present a larger framebuffer at the same window size.

## Proposed design

Prefer rendering a larger world area at the existing integer sprite scale, then fitting the result to the display. Do not implement fractional scaling separately in every sprite, shadow, transparency or collision primitive. Do not simply shrink the existing framebuffer: that cannot reveal additional world content.

Introduce a presentation-owned RenderViewport with width, height and symmetric extra_x/extra_y relative to the stock view. Keep Mp::SX=320 and Mp::SY=200 and World simulation dimensions unchanged.

Proposed configuration (not yet supported):

    [Mods]
    zoom=150

Engine override: zoom=150. Default 100 for backwards compatibility, including headless runs unless explicitly overridden. Initially fixed for a run; clamp to a validated range, initially 100–150. Define zoom as percentage of viewport extent; 150 means 1.5x width and height. Combine with widescreen by multiplying the unzoomed widescreen extent in both axes, retaining aspect ratio. Round dimensions consistently and keep the original camera center invariant.

| Setting (no widescreen) | Logical viewport | Area | Apparent sprite size |
| --- | --- | --- | --- |
| 100 | 320 x 200 | 1.00x | 100% |
| 125 | 400 x 250 | 1.56x | 80% |
| 150 | 480 x 300 | 2.25x | 66.7% |
| 200 (future experiment) | 640 x 400 | 4.00x | 50% |

At 150, the extra extent is 80 logical units horizontally and 50 vertically on each side. For a widescreen baseline W x 200, use 1.5W x 300; total horizontal extension relative to stock is (1.5W - 320)/2, which can exceed the existing 150-unit visibility margin. Do not silently promise full enemy coverage at those combinations.

### Framebuffer and transforms

Extend video sizing to support a presentation-only height and both-axis origin offsets. Audit Screen initialization, base_ox (add a vertical equivalent or generalize it), sub-screens, memory sizes, pitch, clipping, capture, SDL/GL texture allocation, aspect fit and mouse rectangle. Do not apply these changes to collision or simulation screens.

At K=1 the stock 640x400 framebuffer becomes 960x600; at K=2 it becomes 1920x1200, at K=3 2880x1800, and at K=4 3840x2400. Keep Screen::k integer and independent of zoom. Reuse final SDL/GL scaling. Audit automatic K selection against actual viewport dimensions.

### Static layers and smooth scrolling

Expand the read-only gather in World::display and Level::look_at in both axes. Keep activation gathers unchanged. Prefer an explicit render rectangle or extra_x/extra_y rather than changing shared world bounds. For each layer, derive the enlarged rectangle from the same interpolated camera and existing parallax transform. Preserve exact 16.16 rounding, fractional shifts and the extra gather unit needed for smooth scrolling. Avoid applying an extra camera shift twice through Screen origin and per-plane offsets.

Audit repeated background tiles, fog, clouds, weather, bars, fades and map edges; ensure coverage for the full new viewport. Do not expand weather simulation or consume new RNG to fill the view. If necessary, use deterministic presentation-only decoration or retain the original visual limitation.

### Dynamic objects: principal feasibility risk

View::run can already draw objects outside the stock viewport if they are registered and inside the expanded clip. However, original enemies may be absent, dormant, killed or excluded from View outside simulation bounds. The horizontal widescreen margin is not evidence of equivalent vertical coverage.

Audit Visible::is_in/is_in_overscan, Posit::is_in_overscan, log_to_view call sites, enemy lifecycles, builder activation and View capacity. Distinguish:
1. Static map objects: expand read-only gather.
2. Existing simulated entities: draw from existing View entries; if needed, add a presentation-only collection of eligible live objects with no simulation side effects, preserving ordering, shadows, invisibility and interpolation.
3. Uninstantiated enemies: cannot render as live entities without changing simulation. Accept spawn pop-in or cap the zoom to a validated extent. Do not fake active enemies or expand activation merely to fill the frame.

Never modify shared overscan, collision, AI or spawning checks to make the zoom appear complete.

### HUD and input

For the initial prototype, allow the HUD to shrink with the frame, but preserve correct input and stock menu behavior. For the final design, retain original apparent HUD size and screen anchoring with separate world and screen-space transforms. Split plane 9 as needed: world-linked target markers must follow the zoomed world; radar/panel/text/menu/FPS and UI cursor retain screen-space semantics.

Consider downsampling the world into an indexed output surface before drawing HUD, or a compositing approach that preserves legacy palette-dependent transparency, fades and destination-dependent tools. A separate transparent RGBA overlay is not automatically equivalent to the original indexed renderer. Audit screenshots as well.

Mouse handling currently maps the stock view in the widescreen rectangle. Explicitly define screen-to-world and screen-to-original-input mappings; do not change the simulation input format or replay interpretation. Test aim/cursor alignment, movement, UI clicks and clamping. Different live physical mouse gestures may map differently with zoom; identical recorded simulation input must produce identical simulation results.

## Performance

At constant K, 150% zoom increases framebuffer pixels by 2.25x (not necessarily rendering time). Scale 2 at 150% has the same framebuffer pixel count as scale 3 at 100% without widescreen. Measure drawing time, presentation time, FPS, simulation steps/s, memory and texture upload cost on SDL, GL and browser builds. Consider lowering auto K at larger zoom; never reduce simulation tick rate.

## Implementation milestones

1. Proof of concept: fixed startup zoom=150, K=1, widescreen off; expand read-only terrain gathering and framebuffer, preserve original simulation and verify enemy coverage. HUD may temporarily shrink. Check background, parallax, mouse and clipping early.
2. Production startup zoom: configuration, proper HUD/input, widescreen composition, all visual effects, auto K, screenshot behavior and regression tests. Cap or document unsupported extents according to observed coverage.
3. Optional dynamic zoom: only after fixed zoom works. Current framebuffer dimensions and K are chosen once; runtime zoom requires safe buffer recreation or maximum-sized allocation and variable active viewport, plus input and interpolation continuity. Not required for first release.

## Validation / acceptance criteria

- zoom=100: existing golden title frames and stock rendering remain unchanged; no changed simulation checksums.
- Replay every original/golden demo with zoom=150, smooth=0 and smooth=1, K=1/2/3, widescreen off and representative widths 712/1200 (the latter is a stress test, not guaranteed supported). Use the existing --demo/--fast/headless infrastructure, verify full completion and no sync failures. Compare per-tick checksums with zoom=100 where available.
- Replay identical scripted inputs; compare simulation state and activation/creation/destruction events. Include in-between frames (smooth=2) in real-time testing.
- Multiplayer peers with different zoom values must remain synchronized; retain existing wire protocol.
- Inspect captures near all four edges, stationary and moving cameras, diagonal scrolling, map boundaries, parallax, shadows, projectiles, weather, HUD, pause/menu/fades and mouse targeting. Check for visible spawn pop-in, missing objects, buffer overflows and gaps; use sanitizers where supported.
- Verify stable sprite/terrain alignment during interpolation and unchanged apparent HUD size for the production version.
- Confirm acceptable FPS and unchanged simulation-step behavior under load.

No implementation or build has been performed as part of this proposal. The key unknown is how much of the expanded vertical and combined widescreen viewport contains already available dynamic entities without altering original simulation activation. Resolve that experimentally before committing to the final zoom range.

## First implementation scope

The shipped game data in data/!global/main.tdf declares OVERSCANX=150 and OVERSCANY=100: a 620x400 overscan rectangle. A stock-aspect 150% viewport (480x300) fits geometrically, as does typical 16:9. Enemy-specific activation remains unchanged; dormant/missing enemies and pop-in are accepted for now. Initial implementation is startup-only, with the legacy HUD scaled along with the world and the stock input rectangle centered. Night/fog coverage, HUD separation and runtime behavior still require visual validation. No build has been run in the editing environment.

Follow-up: the fog and night overlays now extend their existing visual patterns over the taller viewport. Added --zoom command-line alias, wider gather capacity and combined widescreen/scale demo regressions. These changes require build and visual verification.

CI on the previous commit compiled GCC, Clang and Node/Emscripten; 13 of 14 zoom tests passed on each, with level3 timing out at 300 seconds (not a reported sync failure). Replace per-corner clipped sprite walks with a rasterized stock mask and reflected edge lookup; keep the legacy 100% path unchanged. The optimization requires a fresh CI run and visual comparison.

CI for 4922f2f passed the full GCC, Clang and Node/Emscripten workflows (including the formerly timing-out level3). MSVC failed compiling neutral.cpp because <vector> pulled in <cstdlib> after legacy headers defined _INC_MATH, hiding fabs/fabsf/fabsl declarations. Include the standard header before headers.h. Re-run CI to confirm the Windows correction.

## HUD composition implementation

Keep the output framebuffer at the unzoomed widescreen dimensions. Render the mission world into a larger indexed scratch surface, including world-anchored radar/target markers and mouse aim spot. Resample its palette indices to the output with nearest sampling, then draw registered ship panels and other screen-space UI (messages, FPS, menus, fade, pause) at the original scale. Non-mission screens use the original output directly. No RGBA overlay: palette-dependent HUD tools act on the actual composited destination. Mouse input remains 320x200; mission aiming uses the projected stock world rectangle while menus and non-mission screens use the unzoomed UI rectangle. The world-linked radar symbols still shrink with the scene; constant-size world markers would need a further separate pass. This approach trades some world sampling detail for correct UI size and avoids fractional sprite rendering. Zoom=100 uses the existing direct render path. CI and screenshot/input validation are still required.
