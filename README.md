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

The 32×32 tile fragment compositor is enabled by default for the indexed GPU renderer. To compare against the immediate reference renderer, use `?tiled=0` in the browser (combine with other query options using `&`) or `FF_TILED=0` on desktop. `?tiled=1` and `FF_TILED=1` explicitly enable the tiled path. Modes 0, 1, 2, 3, 5 and 6 with supported geometry and registered LUTs are queued in original order. Sprite artwork and immutable LUT versions are cached in bounded GPU atlases. Each batch uploads RGBA32I sprite records, RG32UI tile offsets/counts, and R16UI instance references. The shader processes each tile's sprite list once in original draw order, sampling each candidate at most once. It reads the pre-batch destination only when the first covered operation depends on it. Sampled LUT rectangles with registered LUTs join the same tile queue. Each sampled command links to the last earlier sampled command covering its source; the shader replays the intervening local commands at that source and resolves the dependency chain without GLSL recursion or per-particle snapshots. Same-coordinate samples use the current accumulator directly. Chains deeper than 16 split the batch exactly; sources outside the destination bounds are included in the pre-batch snapshot. Nonlocal copies, glyphs, unsupported assets and other immediate commands flush the queue; dependent batches take one bounding-region snapshot, not one snapshot per sprite. Atlas capacity and batch/reference limits also force flushes. Performance counters include tile batches, queued sprites/commands, references and data bytes. Browser profiles also include tileSampled and sampledDepthFlushes. Use the immediate reference renderer to compare palette-index parity and benchmark frame times.

### Browser frame profiling

Use `?profile=1` for per-frame CPU timings, workload counters and asynchronous whole-render GPU timer queries, or `?profile=tiles` for separate GPU timer queries around tile draws and background snapshots. Combine with `&tiled=0` for the immediate renderer. The profiler retains the latest 8192 gameplay frames. Reset before reproducing, then use Download JSON or `ffProfile.download()` in the browser console. GPU timings require EXT_disjoint_timer_query_webgl2; use only samples with gpuComplete=true. Whole-render elapsed queries can include GPU idle between submissions; tile timings exclude other draws and uploads. CPU substage timings overlap display/CPU work; candidatePixels is a rough upper-bound count of tile references times 1024, not measured shader iterations. Frame interval includes browser pacing; cpuWorkMs excludes the final browser wait. Instrumentation has overhead, especially per-batch queries, and is off by default.
