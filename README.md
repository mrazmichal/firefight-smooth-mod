# Fire Fight – Smooth Mod

![Fire Fight title screen](docs/screenshots/title.png)

Smooth Mod adds a widescreen view and a GPU renderer to the [Fire Fight port](https://github.com/tosiabunio/firefight-port) of the 1996 top-down shooter by Chaos Works.

## What the mod adds

- **Wider view.** Missions show more of the world on either side at a logical picture height of 400 pixels. The picture fills the window or screen using integer enlargement followed by a sharp bilinear fit.
- **GPU scene rendering.** OpenGL 3.3 on desktop and WebGL 2 in the browser draw sprites, text, shadows and the original palette effects. If GL initialization fails, the game falls back to CPU drawing with SDL. During a mission, the browser build can rebuild its graphics resources after WebGL restores a lost context.
- **Steadier scrolling.** The terrain, world objects and radar use the same camera rounding so they stay aligned as the view moves. Timed missions now draw at the display cadence (VSync or browser animation frames) and linearly predict positions for at most one 33 ms simulation step, without a fixed interpolation delay. Headless and fast tests retain their original cadence.
- **Full-screen startup and skippable intro.** The desktop game opens in full screen. Press any key to skip the intro.

Rain and snow dots also use the exact scene projection: their next known motion is predicted up to one tick, with the render camera's fractional shift, without changing particle sizes, counts, palette colors or the simulation. The legacy CPU path is unchanged. The countdown's Fire explosions also use the exact camera residual, while keeping their original animation and respawn rules.

The mod keeps the original mission rules and simulation pace. Replay tests check that recorded demos stay in sync, including with the wider view. The browser port, keyboard, mouse and controller support, and LAN and relay multiplayer come from the upstream port.

## Running

- **Web:** [Play Fire Fight – Smooth Mod](https://mrazmichal.github.io/firefight-smooth-mod/) (click to start).
- **Desktop:** build it (below) and run `firefight`. It finds `data/` and `music/` in the repository. Other options: `--data <dir>`, `--music <dir>`, `--pref <dir>`.

For experiments, `smooth=1` keeps fine positions at the original tick cadence, `smooth=0` disables smooth positions, and `smooth=2` is the high-FPS default. `prediction_correction=12` enables optional 12 ms exponential visual correction (default off). On the web use `?smooth=2&prediction_correction=12`. These are development switches, not required for normal play.

## Building

Needs CMake 3.25 or newer, Ninja, a C++17 compiler and [vcpkg](https://github.com/microsoft/vcpkg) (`VCPKG_ROOT` set), or SDL2, SDL2_mixer and ENet from your system.

```sh
cmake --preset linux-gcc                 # or windows-msvc, linux-clang, macos-clang
cmake --build --preset linux-gcc-release
ctest --preset linux-gcc-release         # replays, golden frames, sound, network
```

The browser build uses the Emscripten SDK: `cmake --workflow --preset web-emscripten`.

## Controls

| Key | Action |
|---|---|
| Cursor keys or W, A, S, D | Forward, back, turn left, turn right |
| Space | Primary fire |
| Ctrl | Secondary fire |
| Z, X | Strafe left, right (or Alt with the turn keys) |
| Shift | Turbo; Caps Lock locks it |
| 1–6, Page Up, Page Down | Choose a weapon, previous, next |
| Keypad −, +, Enter | Previous item, next item, use item |
| F1 | Help, with all the keys |
| F2 | Current objective |
| F11 | Control device: keyboard, mouse or game controller |
| Grave accent (left of `1` on a US keyboard) | Toggle the FPS counter during a mission |
| Esc | Open the game menu |
| Pause | Pause |
| Alt+X (Cmd+Q on macOS) | Quit |

On touch devices the web page offers Auto (default on every load), Touch or Desktop controls (`?touch=touch` forces touch). Touch uses a 400-pixel-high picture with a width chosen from the landscape viewport at startup (640–712, aligned to four pixels and capped at the nearest aligned 16:9 width; wider displays have side bars), and two equally sized floating circular sticks, with a fixed default travel diameter of 249.50268 CSS pixels and a fixed thumb disk diameter of 57.1128597 CSS pixels, matching the previous geometry at an 800 × 360 CSS pixel landscape viewport. These sizes are independent of viewport and device pixel ratio. The concentric-circle button on the left during a mission opens a shared travel-radius slider (50–150% in 5% steps, saved in localStorage); the thumb disk, its icon and the 10 CSS pixel origin marker retain their default visual sizes regardless of this setting; the size dialog shows two non-interactive previews with fixed centers, offset thumb disks and dashed circles matching the selected travel radius. The previews disappear when the dialog closes. Touch input is neutral while this dialog is open. It requests the ordinary game Pause action and releases only a pause it acquired, using the original input/recording/network path and waiting for the engine to acknowledge each pulse. Touch anywhere on the left or right half of the screen (except HUD and system buttons) to spawn the corresponding stick at the touch point; drag relative to that fixed origin, and release to hide and reset it. Each finger keeps its initial stick even when crossing the screen center. Only a fixed hollow 10 CSS pixel origin marker and the translucent thumb disk with its original movement or aiming icon are visible. The disk changes color when boost or fire activates. Both are hidden on release. The left stick requests a screen-relative movement heading. In single-player, every simulation tick mixes the original longitudinal and lateral motor impulses according to the requested heading relative to the actual hull. The motor duties are limited to their original full power and total thrust to the stronger original motor's impulse; stronger sideways thrust still gives faster evasive acceleration. The original pure motor endpoints, speed limits and projection are retained, with automatic braking blended continuously between forward and pure strafe. Inertia means the actual velocity does not instantly match the requested heading. Multiplayer retains the previous eight-sector digital movement for compatibility with older peers. New single-player recordings use a distinct heading-code range without changing the packet layout; older recordings remain supported. In Keyboard emulation, the right stick selects the desired screen-relative hull heading; the original digital turn actions rotate the ship toward it and weapons use the original keyboard aim assist. In single-player Mouse emulation, the left stick drives and turns the hull toward the travel heading, as with the original PC mouse travel action. The right stick aims the weapon directly and fires independently of the hull, with no keyboard aim assist. Releasing it stops firing and retains the last weapon heading. Multiplayer retains the keyboard fallback for compatibility with older peers. Both sticks have a 5% radial dead zone. Turbo (left) and keyboard-mode fire (right) start at 90% of the radius and stop below 80% or on release; mouse-mode fire starts as soon as the right stick leaves the dead zone. The touch Boost Lock setting is independent of the desktop setting. The original inertia, turning rate and turbo remain. Older mode-3 recordings remain supported during playback. Tap a weapon slot to select it; tap the left/right third of the original inventory panel to cycle items, or its center to use the selected item. No extra inventory buttons are drawn. Outside missions tap menu items directly (including radio choices and slider tracks). Swipe the mission carousel vertically to browse, tap a mission thumbnail to select it, and tap the selected thumbnail or mission title to start. Network level rows can also be tapped. Navigation buttons remain as a fallback. Fullscreen stays in the top-right slot; pause/resume is shown only in a live or paused mission and the objective button only in active single-player gameplay. Dialogs and touch buttons share the same visual style. Fullscreen and landscape locking are best effort. The mobile UI is experimental. Run `node tests/mobile_controls_test.js` for the touch geometry and radial math test.

With mouse steering, the right button flies towards the pointer and the left button fires. With a game controller, the d-pad or the left stick steers, A fires and B is turbo.

## Network play

One player hosts, the others join:

```sh
firefight --host 2              # host a game for 2 to 4 players and wait for them
firefight --join 192.168.1.20   # join the game at that address
firefight --join lan            # or find it on the local network
```

The game uses UDP port 19960; `--port <port>` changes it. Once everyone has joined, the players choose a map together, and the game starts when all of them have accepted the same one.

Players who can't reach each other directly, over the internet or from a web browser, can meet on a relay server (`ff_relay`, in `tools/relay/`). Everyone connects out to it, so no port needs opening. The host gets a six-character session code and tells it to the others:

```sh
firefight --host 2 --relay relay.example.com     # prints "session code K7M3QX"
firefight --join K7M3QX --relay relay.example.com
```

In a browser, use `?host=2&relay=relay.example.com` or `?join=K7M3QX&relay=relay.example.com`. Browser and desktop players can share a game through a self-hosted relay. Browser connections require TLS. Setup and the upstream port's local relay test results are in [`docs/porting.md`](docs/porting.md). The game waits for every player's input each simulation step, so long network round trips can slow it down.

## Credits

- The Smooth Mod: Michal Mráz.
- The original widescreen implementation: Ma77i7yahu ([fire-fight-port-mods](https://github.com/Ma77i7yahu/fire-fight-port-mods)).
- The port: Maciej Miąsik ([tosiabunio/firefight-port](https://github.com/tosiabunio/firefight-port)).
- The game: Chaos Works, Electronic Arts and Epic MegaGames (1996). Full credits are in the upstream README.

## License

- **The code written for the port and the mod** is under the [0BSD license](LICENSE).
- **The original Fire Fight** (the 1996 source code, data and soundtrack) is © 1996 Chaos Works, Electronic Arts and Epic MegaGames. It comes with **no license**: it is here to preserve the game, and will be taken down if a rights holder asks.

### Tiled indexed renderer

The 16×16 tile fragment compositor is enabled by default for the indexed GPU renderer. Select the indexed backend and compare against its immediate reference renderer with `?renderer=indexed&tiled=0` in the browser or `FF_RENDERER=indexed FF_TILED=0` on desktop. A 64-byte command describes sprites, solid/LUT rectangles, glyphs, independent copies, sampled effects and supported scene copies. Commands remain in original order. Artwork uses the existing ten-layer RG8UI array atlas with skyline packing, mission preload and page LRU; raw glyph/copy cache entries are invalidated on page eviction. A complete cleared pass writes palette indices in one full-screen draw without a background snapshot; the existing presentation shader resolves the palette in a second draw. Sampled effects replay earlier source-pixel commands in the shader. Ordered SHCOPY spans resolve original source coordinates on the CPU, and spatial-copy prefixes use bounded iterative shader evaluation. Unsupported keyed overlap, depth/capacity limits, pinned-page exhaustion, explicit captures and intermediate presentations retain exact fallback paths. Two draws per complete gameplay frame are a target, not a guarantee. Profiling exposes capacity/dependency flushes, atlas evictions, copy fallbacks and actual scene/presentation draw counts.

### RGB renderer

For CPU diagnostics, `profile=1` now records coarse inclusive acquisition, palette,
terrain gather, terrain emission, dynamic object, HUD, RGB flush and presentation
times, as well as RGB instance counts/bytes, bounding-box fragment candidates and
RLE-size cache hits/misses. `profile=split` separately times RGB flush and final
presentation GPU command ranges (not the whole-frame query; late atlas uploads
outside a flush are excluded). Use the same display and demo for comparisons.
Timing scopes are diagnostic only; nested CPU scopes are not additive.
RGB sparse geometry is enabled by default; compare with `rgb_sparse=0` (web)
or `FF_RGB_SPARSE=0` (native). Coverage bounds and up to eight disjoint bands are
computed from the decoded RLE mask when atlas assets are loaded. Only raster
bounds change; original sampling geometry and effects remain unchanged.
Non-integral fixed-point texel steps and raw copies/glyphs retain the old path.
Split only when the clipped area savings justify the extra instances.
`rgbSparseSavedPixels` counts logical rectangle area removed before blend-pass
expansion (including submissions later discarded by a clear); the existing
`rgbCoveredPixels` counts submitted instance rectangle area after expansion.
Use `profile=detail` for the deliberately intrusive diagnostic run: per-frame
object-class/priority/shadow call counts and transform/draw timings, and submitted
sprite variants by asset ID/name/phase/mirror with candidate rectangle area and
source coverage. Coverage is measured once per decoded atlas asset; estimated
covered destination area uses the whole source density, not the clipped mask.
Asset counts are logical submissions, not expanded multi-pass instances, and
may include commands later discarded by a full clear. The detail ring retains
2048 frames. Compare performance using `profile=1`, not detail mode.

RGB is the default GPU renderer. Select the indexed alternative with `?renderer=indexed` in the browser or `FF_RENDERER=indexed` on desktop. The CPU fallback remains available.

RGB uses the same exact 16.16 scene projection and half-open coverage, nearest texel sampling (exact integer fast path or interpolated local UVs), and ten-layer indexed artwork atlas, but rasterizes instanced quads into an RGBA8 scene. The ten display palette variants are resolved in a shared sprite shader. Consecutive commands with compatible blending are submitted together: premultiplied alpha for ordinary artwork, transparency and tint; destination multiply-add for brightness masks. Strong brightness effects use additional instances in the same blend batch. Sampled particles locally brighten every covered destination pixel instead of sampling one index and broadcasting it. RGB commands carry effect parameters directly, without generating, publishing, validating or uploading indexed effect LUTs. When RGB is selected, legacy Tool/Tsp tables are materialized only if an actual CPU/indexed consumer needs them, using the palette captured at configuration. The exhaustive closest-color table is skipped unless an indexed run or asset CRC dump requests it; direct indexed color selection remains exact. The RGB GPU path does not build tile lists. Presentation uses hardware nearest filtering. The neutral gamma curve only clamps channels to the legacy maximum (252); non-neutral gamma is applied once to a scene-sized RGBA8 target before enlargement. This target is allocated lazily and adds one presentation draw only when required. Non-integer sprite scaling uses interpolated UVs instead of the indexed renderer's 15-step integer division, so exact texel-boundary ties may differ.

Before each RGB instance upload, a bounded 32-command lookback attempts to join brightness batches by moving light instances only across ordinary commands whose clipped pixel bounds are disjoint. Both blend modes retain their internal order; overlapping draws and all flush boundaries preserve original order. There is no global light or shadow sort. Gamma behavior is unchanged: the existing final RGB approximation is retained. Indexed framebuffer self-copies, unsupported semantic LUT effects and assets that cannot fit the atlas are rejected rather than sent to an incompatible integer framebuffer shader. Palette quantization is not part of presentation; legacy explicit index diagnostics approximate the closest palette index. RGB screenshots are true color. Gamma on reserved palette entries is approximate after RGB composition. The RGB backend is not yet validated for visual equivalence across all scenes and viewport scales.

### Browser frame profiling

Use `?profile=1` for per-frame CPU timings, workload counters and asynchronous whole-render GPU timer queries, or `?profile=tiles` for separate GPU timer queries around tile draws and background snapshots. Combine with `&renderer=indexed&tiled=0` for the immediate renderer. The profiler retains the latest 8192 gameplay frames. Reset before reproducing, then use Download JSON or `ffProfile.download()` in the browser console. GPU timings require EXT_disjoint_timer_query_webgl2; use only samples with gpuComplete=true. Whole-render elapsed queries can include GPU idle between submissions; tile timings exclude other draws and uploads. CPU substage timings overlap display/CPU work; candidatePixels is a rough upper-bound count of tile references times 256, not measured shader iterations. Frame interval includes browser pacing; cpuWorkMs excludes the final browser wait. Instrumentation has overhead, especially per-batch queries, and is off by default.

### Browser rendering and progress

High Resolution remains a selectable legacy checkbox but does not change rendering. The GPU uses the usual 400-pixel-high hires-art target (or drawable resolution with the explicit `render_low=0` override), regardless of the stored checkbox value. The CPU fallback likewise draws hires artwork.

The existing pilot records (completed missions, statistics, inventory, difficulty and settings) are automatically loaded from IndexedDB. Completed missions are checkpointed immediately; the browser additionally saves on mission advance and on closing the game menu or changing resolution. A small synchronous localStorage journal of pilot and settings files protects against closing the tab before asynchronous IndexedDB writes finish; it is replayed on startup and cleared after a successful sync. No cloud account is used. This is mission-level progress, not an in-progress mission save. Storage is browser/origin-specific and can be cleared or blocked by browser settings.

In touch mode at the single-player mission selection screen, tap the **Reset Progress** icon (person with an X) below the menu button at top left. The OK and Back buttons remain in the bottom-right navigation. The original in-game options menu is unchanged. The confirmation defaults to Cancel and uses a red-outlined destructive Reset button on the shared dark background. Confirming resets the current player's selected difficulty campaign to mission one, clears mission statistics and restores the original starting ammo and empty item inventory. Settings, other players/difficulties and recorded demos are preserved. The reset is saved through the ordinary pilot record and browser persistence path. It is not available during a mission or in multiplayer.
