# System and feature catalog

## How to read
A system is a logical responsibility, not necessarily a separate C++ library. Files can belong to multiple systems; the listed primary files are navigation anchors, not an exhaustive include graph. Paths are relative to the repository: G = source/game/, R = source/engine/1sp/, I = source/engine/1ee/. All listed source paths were found in one or both pinned trees; native CPU header exists only in donor. Full source inspection was selective. Status: E = existing implementation, P = partial/experimental, G = gated, A = absent as a coherent feature, U = usage not independently verified. E never implies tested or complete. No invented percentages.

Runtime stages: B boot/config; I input/events; T authoritative tick; S snapshot; V visual frame; W world composition; H HUD/UI; R command execution; P palette/present; L lifecycle across all stages.

| ID / system | Features and responsibility | Primary source files | Depends on / contract | Runtime | CPU / GPU at baseline | Merge decision |
|---|---|---|---|---|---|---|
| S01 Platform & startup | SDL init, config, desktop/web/headless, focus | G main.cpp, sysset.cpp/.h; source/compat/browser.cpp/.h; R 1sp_renderer_config.h; web/pre.js; source/CMakeLists.txt | OS/SDL, build; selects backend and lifecycle | B,L | E / E, GPU renderer config | KEEP GPU selection; ADAPT missing platform fixes |
| S02 Input | keyboard, mouse, joystick, virtual keys, live peek | I 1ee.h, 1ee_kbrd.cpp, 1ee_mous.cpp, 1ee_virt.cpp, 1ee_joys.cpp | S01 events; S08 inverse mapping; live peek must not consume tick input | I,T,V | E+live / E, no live API | PORT live API; retain GPU mouse mapping |
| S03 Tick & scheduling | fixed tick, frame pacing, independent FPS, polling | G game.cpp, kbdsta.cpp/.h, smooth.cpp; I 1ee_timr.cpp, 1ee_main.cpp; source/compat/browser.cpp | S01,S02,S04; timer and queued step precedence | T,V,P | E / E | KEEP GPU loop; compare donor semantics |
| S04 Authoritative gameplay | physics, RNG, collision, AI, weapons, activation, demo/network | G game.cpp, world.cpp, my.cpp, myweap.cpp, gobj.cpp, alien.cpp, build.cpp, nonet.cpp, kbdsta.cpp; I 1ee_demo.cpp, 1ee_netw.cpp, 1ee_enet.cpp | S02 tick input; game data; owns mutable state | T | E / E | KEEP simulation, no feature expansion |
| S05 Snapshots & interpolation | capture position/camera after tick, visual fraction, discontinuity handling | G smooth.cpp/.h, view.cpp/.h, game.cpp, my.cpp | S03 tick, S04 confirmed state, S08 math; read-only frame | S,V | E / E | ADAPT donor missing semantics; retain GPU exact residual |
| S06 Active prediction | non-consuming input, detached local ship movement, heading, bounded forecast | G my.cpp/.h, smooth.cpp/.h; I 1ee.h, 1ee_kbrd.cpp, 1ee_mous.cpp, 1ee_virt.cpp; R 1sp_visual_phase.h | S02 live peek,S04 value state,S05 snapshots,S07 camera; no game mutations | V | G / A (policy helpers exist) | PORT coherent feature, not CPU native target |
| S07 Visual camera | shared visual camera, followed ship, plane origin and parallax phase | G smooth.cpp/.h, my.cpp, world.cpp, neutral.cpp | S05; optional S06 forecast; S08 fixed math | V,W | E / E | KEEP GPU exact plane origin; adapt forecast jointly |
| S08 Spatial geometry | logical art coordinates, 16.16, clipping, viewport, projection/inverse, HUD layout | R 1sp_viewport.h, 1sp_visual_phase.h, 1sp_gpu_geometry.h, 1sp_gpu_terrain_math.h; I 1ee_mouse_geometry.h | Pure math, drawable size supplied by S17; no dependency on renderer implementation | V,W,H,R,I | E / E | KEEP GPU superset; compare CPU sampling reference |
| S09 Assets & palette data | indexed RLE/FLC, sprites, font, palette/LUT, cache revisions | R 1sp_flic.cpp/.h, 1sp_flic_decode.h, 1sp_data.cpp, 1sp_font.cpp, 1sp_pale.cpp, 1sp_gpu_rle.h; G data.cpp,lut.cpp | original game data; S04 collision consumes CPU data separately | B,W,R | E / E | KEEP equal blobs; no re-port |
| S10 World gathering | read-only level gather, static/dynamic objects, painter order, expanded coverage | G world.cpp/.h, view.cpp/.h; R 1sp_lev.cpp,1sp.h | S04 state, S07 camera,S08 geometry,S11 margins | W | P / P | KEEP GPU gather/projection; compare donor bounds |
| S11 World viewport features | widescreen, zoom-out, expanded scene extent | R 1sp_vdrv.cpp,1sp_vide.cpp/.h,1sp_viewport.h; G game.cpp,world.cpp | S08,S17 drawable; S10 gathering, S12/S13/S14 consumers | V,W,H | G zoom / G zoom (replay override) | KEEP GPU scope; adapt donor semantic differences |
| S12 Environment | terrain, backdrop, parallax, rain, snow, fog, cloud, night, lightning | G neutral.cpp/.h,world.cpp,gman.cpp; R 1sp_visual_phase.h,1sp_gpu_terrain_math.h | S07,S08,S10,S11; S15 commands; simulation weather stays S04 | W | P / P | KEEP GPU paths; ADAPT coverage/anchor corrections |
| S13 HUD & overlays | ship HUD scale, radar, menus, pause, fade, FPS, messages | G view.cpp,my.cpp,game.cpp,neutral.cpp,menu.cpp,msg.cpp; R 1sp_vdrv.cpp,1sp_viewport.h | S08,S11; S04 read-only values; S15 drawing | H | P / P | KEEP GPU scoped HUD; compare donor behavior |
| S14 Mouse aiming | inverse presented viewport, zoom, HiDPI, menu/world separation | I 1ee_mous.cpp,1ee_mouse_geometry.h; R 1sp_vdrv.cpp,1sp_viewport.h; G my.cpp,game.cpp | S08 inverse, S11 active zoom, S17 last presented layout; supplies S02 | I,V | P / P | KEEP GPU remap/aim gate; adapt live pointer |
| S15 Render command contract | Screen ops, SurfaceStorage/View authority, ordered commands, glyphs/LUT/copies, scoped binding | R 1sp.h,1sp_render.h/.cpp,1sp_scr1.cpp,1sp_scr2.cpp | S09 assets,S08 geometry; S16 backend implements interface | R | E+CPU native additions / E+GPU native additions | KEEP GPU contract, no wholesale replacement |
| S16 Backends | CPU raster, indexed GL/GLES/WebGL, native physical root/projection | R 1sp_render.h,1sp_gpu_backend.h,1sp_gl.cpp/.h,1sp_gpu_effects.h,1sp_gpu_geometry.h,1sp_vdrv.cpp; donor R 1sp_native_cpu.h | S15,S08,S09; S18 resources; S17 target | R | E CPU + G native CPU / P native GPU + E indexed | KEEP GPU native + legacy CPU; DEFER native CPU |
| S17 Device & presentation | palette resolve, swap, viewport, resize, screenshots, context recovery | R 1sp_vdrv.cpp,1sp_vide.cpp/.h,1sp_gl.cpp/.h; source/compat/browser.cpp/.h | S01,S08,S16,S18; owns output target and last layout | B,P,L | E / E+GPU generation | KEEP GPU authority/recovery; adapt missing lifecycle |
| S18 GPU resources & optimization | cache, atlas, batches, instancing, scratch copies, generation | R 1sp_gpu_cache.h,1sp_gpu_atlas.h,1sp_gpu_batch.h,1sp_gpu_backend.h,1sp_gl.cpp | S09 assets,S15 ordering,S17 context; atlas before batching | R,L | basic GPU scaffolding / P opt-in atlas/batch | KEEP GPU; no speculative optimization |
| S19 Mission lifecycle | reset snapshots, View references, camera rebind, resource recreation, menu transitions | G game.cpp,gman.cpp,world.cpp,view.cpp/.h,smooth.cpp/.h; R 1sp_vdrv.cpp | S04 ownership,S05 snapshots,S07 camera,S17 device,S18 resources | L | E / E | ADAPT missing fixes; never restore stale CPU pixels |
| S20 Audio / unaffected engine | sound/music, browser audio, original game flow | source/engine/1ss/1ss.cpp/.h; G game.cpp; source/compat/browser.cpp | S04 events,S01 platform; not a new feature | T,L | E / E | Compare donor platform differences; no audio redesign |

## Feature placement index
| User-visible feature | Owner / collaborators | Where executed |
|---|---|---|
| Independent FPS | S03/S05/S17 | tick polling then visual frames between ticks, present |
| Smooth sprites and ship | S05/S08/S15/S16 | snapshot then per-object visual resolution, command emission |
| Smooth camera | S07/S05/S06 | once per visual frame, shared across world layers |
| Native resolution | S16/S08/S17 | target acquisition, command projection, physical present |
| Widescreen and zoom | S11/S08/S10 | frame layout and world gather, before projection |
| Correct environment | S12/S07/S08 | ordered world layer composition |
| HUD scaling | S13/S11/S08 | separate pass after expanded world |
| Accurate aiming | S14/S02 | input sampling using displayed transform; world mode only |
| Active prediction | S06/S02/S05/S07 | visual frame preparation, detached forecast |
| GPU performance | S18/S16 | ordered command execution, palette resolve/present |
| Restart/context recovery | S19/S17 | invalidate/rebind around lifecycle transitions |

## Source anchors verified by direct inspection
- GPU G game.cpp:481–595 main loop/tick/frame; 917–981 composition and HUD.
- GPU G world.cpp:65–140 read-only per-plane gather and exact residual.
- GPU G smooth.cpp:261 tick_done, 326 begin_frame, 457 visual_position, 515 view_object, 581 prepared_plane_exact.
- GPU R 1sp_vdrv.cpp:327 refresh_native_target, 363 draw_expanded_world (validated_zoom=false), 407 draw_zoom_hud, 417 init, 636 present.
- GPU R 1sp_render.h:12 Role/Authority, 20 SurfaceStorage, 95 SurfaceView, 124 Command, 165 Backend, 195 CpuBackend, 279 ScopedRenderTarget.
- GPU R 1sp_viewport.h:13 picture_viewport, 29 project_edge, 45 zoom_extent, 55/61 project/unproject_zoom_edge.
- GPU R 1sp_visual_phase.h:27 terrain_origin_fixed, 91 PredictionEligibility, 97 prediction_allowed.
- CPU G my.cpp:1120–1190 detached VisualMotion and predict_visual, visual_phase; G smooth.cpp:62–85 gated prediction state and 400+ frame eligibility; I 1ee.h live_xy/live_scan/live_is; I 1ee_virt.cpp:224 live_is.
Links: [GPU game](https://github.com/mrazmichal/firefight-smooth-mod/blob/008422136feddc431ebc875fa78b66f5270eb1f9/source/game/game.cpp), [GPU world](https://github.com/mrazmichal/firefight-smooth-mod/blob/008422136feddc431ebc875fa78b66f5270eb1f9/source/game/world.cpp), [GPU video driver](https://github.com/mrazmichal/firefight-smooth-mod/blob/008422136feddc431ebc875fa78b66f5270eb1f9/source/engine/1sp/1sp_vdrv.cpp), [CPU ship](https://github.com/mrazmichal/firefight-smooth-mod/blob/6396392a4a5d0bf94e277a3ca3b03ee8bca44113/source/game/my.cpp). Line numbers refer only to pinned revisions.
