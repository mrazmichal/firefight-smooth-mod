# Mission update / rendering split — extraction checklist

Status: historical design and source inventory, 2026-11-29. Branch: experimental/mission-render-separation. Audit baseline: 9d6805a. Reference inventory; current task order and status are in the [active GPU integration plan](gpu-integration-plan.md). Original [architecture proposal](https://github.com/mrazmichal/firefight-smooth-mod/blob/c83ae5d5ac6826556b26ac0f1ff5a98a6baa40ec/docs/mission-render-separation-and-prediction.md) is historical. No implementation is implied.

## Contract

Preserve the relative order of original gameplay operations and separately preserve the order of draw operations. Move gameplay mutations and legacy tick-based visual updates into the update phase. Rendering reads completed state and writes only presentation-owned buffers. Initially retain one thread, the original Eem/Timer/KbdStat protocol, 33 ms ticks, RNG, checksum boundary, pause/menu conditions, activation camera and layer order. Do not restore ffRafLoop, add RNG, rewrite physics or require full world copies. Distinguish authoritative gameplay from cosmetic updates; both may run on the update side. Rendering must never consume a gameplay event.

## Agreed responsibility split: Simulation, Presentation, Renderer

There are two logical loops, not three threads or three independent schedulers. The fixed-step gameplay/update loop (~33 ms) produces confirmed game state. The independent frame loop first prepares a visual state (Presentation), then draws it (Renderer). Presentation is a preparation stage inside the frame loop, not a second simulation.

1. Simulation controls the creation of effects.
2. Simulation controls effect lifetime and destruction independently of drawing.
3. Simulation controls the timing and phase of existing game animations; the renderer displays the selected sprite/frame. Any optional cosmetic-only visual refinement must not change the authoritative phase or lifecycle.
4. Simulation determines actual object motion and the authoritative camera, publishing positions and other state needed for display.
5. Presentation derives a smooth visual representation from confirmed simulation state: interpolation, extrapolation, optional input-based visual prediction, camera smoothing, and parallax transforms. None of these calculations feed back into gameplay.
6. Renderer only draws prepared visual data in the original draw order. It never advances simulation, animation phase, effect lifetime, gameplay RNG, or authoritative state. It does not need to know the simulation tick frequency or how the supplied positions were calculated.

| Operation | Simulation / update | Presentation (frame preparation) | Renderer (draw) |
|---|---|---|---|
| Objects, projectiles and camera | Authoritative positions, velocities, lifecycle | Visual positions for frame time, with discontinuities handled | Draw at supplied positions |
| Existing animation | Advance phase at original cadence | Select/prepare sprite corresponding to confirmed phase; optional visual-only refinement | Draw supplied sprite |
| Lightning / shotgun flash | Create, advance phases and expire effect by update time | Prepare intensity, sprite, and visual position | Draw while active; never consume event |
| Parallax layers | Authoritative camera and existing layer parameters; any independent layer motion | Derive layer transforms from one common smooth visual camera, using original parallax coefficients and independent layer offsets where applicable | Draw layers at supplied transforms in original order |
| Gameplay RNG and checksums | Preserve original calls and boundaries | No gameplay RNG or writes | No gameplay RNG or writes |
| Graphics buffers and composition | No dependency on drawing | Prepare visual commands/state | Own framebuffer, graphics scratch buffers, clipping, compositing and output |

For example, simulation supplies camera X=100 and X=108 on consecutive ticks. At interpolation fraction 0.5, Presentation supplies visual camera X=104 and calculates corresponding parallax layer transforms. Renderer draws the resulting frame without knowing those tick positions or the interpolation fraction. Use the same visual camera and coordinate conventions for every layer; do not independently smooth layers in a way that creates drift. Preserve original rounding/wrapping and layer coefficients when reproducing the legacy look. The activation camera and activation bounds remain authoritative and must not follow the predicted visual camera or widescreen viewport.

The existing Smooth class is the natural starting point for Presentation. Initially this may remain a single-threaded refactoring using safe reads of live state between ticks; a full immutable snapshot or a separate thread is not a prerequisite. Preserve gameplay operation order and drawing order separately, auditing any dependencies across the old interleaving. A missed frame may hide an effect but cannot prolong, shorten, or otherwise change its simulation lifetime.

## Extraction inventory

| Source / operation | Gameplay / update | Render | Caveat |
|---|---|---|---|
| Game::main_loop / run_service (game.cpp) | Input, physics, AI, collisions, lifecycle, messages, menus, legacy post-step phase | Schedule drawing and present | Keep existing tick protocol; isolate pacing changes |
| World::display / activate_display_layers (world.cpp) | Builders on layers 1–8, original traversal, camera bounds and gates; existing layer 9 pass unchanged | Gather with builders disabled; draw layers and View::run in original order | Existing experiment changes frequency from per batch to per tick; validate |
| Level::look_at / build (engine/1sp/1sp_lev.cpp) | Builder callbacks, bo_mustupdate, Level::update, mutations of map objects | Gather with byes=0, scratch buffer and sort | Verify region traversal if a builder mutates objects |
| RotatRight, RotatLeft, PingPong (build.cpp) | Advance status, phase, aux counters, type transitions | Draw current type and phase | Do not assume phase/type is only cosmetic |
| RandomWait | Advance status and aux counters, change type | Draw state | No direct RNG call |
| SRotatRight, SRotatLeft, SPingPong, Prepare | Timer-based phase, counters, type transitions | Draw state | Preserve historical repeat semantics |
| Global builders: Alien, Mine, Switch, Unblock, Light, Door, Destroy, Cannon, Landplace, Teleport, Collect, Capsule, Generator, Brick, MorphDest, Base, MyCannon, Raft, Buoy, Thief, Secret, Smoke | Existing construction, activation, messages, counters, collision registration, lifecycle | Draw existing objects | Do not duplicate layer 9/global builders; verify registration and map usage; many reject DISPLAYING context |
| View::run / add / flush (view.cpp) | Existing view-list construction; extract relevant mutations in virtual draw callees | Traverse plane/priority order, shadows before/after, visual offsets | Audit indirect calls and object lifetime |
| Rain::run / draw_object (neutral.cpp) | Original RNG calls, lightning generation, lifetime/intensity transitions, thunder audio, rain motion | Draw rain and brightness from state, no lflag/counter writes | Two-phase lightning, discussion below |
| Fog::run / draw_object | Initialize/update dimensions before wrap; update position | Draw parallax | Verify hires/lores units, detail toggle, initial tick |
| Radar::compute / draw / login (gobj.cpp) | Existing targeting, X/Y and target state | Draw radar; local scratch for points or read prepared buffer | No gameplay consumer of points established; verify cursor side effects |
| Weapon::run / draw_object (myweap.cpp) | Existing shot creation, ammo, recoil; confirmed shot time and visual lifetime | Draw flash without clearing cannon_fire | Choose reference-equivalent flash lifetime, not automatically the 10-tick expiry |
| Myship::display_service (my.cpp) | Keep existing simulation calls, cloak/shield timers, warnings, flash and view registration | draw_normal, draw_cloak, draw_trailers, draw_engine, draw_object and draw_shadow | Name is misleading: display_service already executes in simulation |
| Alien/alienwea/myweap object and shadow draws | Existing run methods and weapon logic | Existing sprite/light/shadow operations | No direct authoritative mutations identified in inspected draw bodies; audit helpers |
| Neutral effects, doors, destruction, countdown, collect, snow, clouds, background | Existing run methods and authoritative animation/lifecycle | Draw current states, lighting and parallax | Rain and Fog exceptions above; audit helper calls |
| MManager::run / display (msg.cpp) | Keep rand=RAND at original position and message timers | Portrait reads cached rand; text rendering | No RNG change needed |
| Rand (gobj.cpp/h) | Preserve original 1024-entry table, index, lock/unlock and call order | No gameplay RNG calls | Lock is a debug guard, not a runtime barrier; retain cosmetic RNG consumption already in update |
| Game::display_service screenshot | Input request, completion notification through explicit presentation event if needed | Capture frame; presentation-owned request handling | No gameplay dependence; do not make screenshot completion a condition for simulation |
| Game::draw_snail | None needed for gameplay | Presentation animation based on time | Avoid animation acceleration at high FPS |
| ButtItem::draw / RButtItem::draw (item.cpp) | Existing menu selection/status logic | Derive label glyph in local buffer rather than mutate stored text | UI-only |
| Menu, Fade, HUD, NetMsg, Debug, Print | Keep existing simulation/menu service and timers | Draw current state | Audit indirect helpers; no need for redesign |
| Smooth, Screen, Video, SDL/WebGL | Capture existing position history after completed update; no predicted values fed back | Presentation (Smooth): interpolation, visual camera, parallax and subpixel transforms; Renderer (Screen/Video/backend): draw prepared data, clipping/culling, pixel operations and output | No new rAF loop; preserve rendering order; audit low-level calls |

## Lightning: proposed design

Rain::run sets ltime=150 in units of 1/1024 second (~146.5 ms nominal). Rain::draw_object draws strong light for ltime>75, sets lflag=1, otherwise draws weaker light and sets lflag=0; it clears counter. Next run reads lflag and forces ltime=1. At ordinary one-render-per-tick cadence, the observed code path therefore yields approximately one strong tick and one weak tick (~66 ms total), not the nominal 146.5 ms. This depends on detail, weather, tools and whether a frame was rendered. Extra frames can miss the flash because counter was consumed by drawing.

Proposed: update creates the lightning event, publishes strong then weak phase and ends it independently of drawing. Draw every frame within the corresponding phase. Retain original RNG consumption (including unconditional RAND%MAXTHUNDER) and original thunder ordering; trace reference audio before changing it. A missed render must not extend lightning. Exact 66 ms duration is a candidate based on code, not a measured or approved behavior; confirm with reference trace. No new RNG.

## Open decisions / validation

- Builders: establish actual registrations per layer/map, preserve traversal and relevant dependency order; compare regular rendering with batched ticks and no rendering. Preserve checksum and RNG boundaries initially.
- Rain: confirm intended strong/weak durations and thunder timing, compare reference recording. Detail level must not change authoritative RNG sequence.
- Fog: initialize dimensions correctly before first update and at mode changes.
- Radar: prefer presentation-local scratch if only used visually.
- Shotgun flash: use confirmed shot time; measure original visible duration before choosing a time-based duration.
- Screenshot and UI: presentation-owned state is allowed; no feedback into authoritative gameplay.
- Single-threaded live reads are acceptable initially if object lifetime is safe; full immutable snapshots and prediction are later phases.
- Test original and golden demos, per-tick RNG index, checksums and wider state hash; builder traces, collisions, switches and doors. Compare same tick-assigned inputs at zero, 30/60/120/144/240 FPS and irregular rendering, exercising the experimental path (legacy headless bypass is insufficient). Also verify multiplayer, pause, menus, focus recovery, JSPI/Asyncify and desktop.

## Scope

Static inspection of mission rendering and object draw methods at baseline 9d6805a. Not a complete transitive audit of every helper, graphical backend or non-mission screen. No runtime measurements or code changes in this document. Decisions are proposals unless explicitly agreed; refine as discussion continues.
