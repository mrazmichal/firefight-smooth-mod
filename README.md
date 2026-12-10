# Fire Fight – Smooth Mod

![Fire Fight title screen](docs/screenshots/title.png)

Smooth Mod adds a widescreen view and a GPU renderer to the [Fire Fight port](https://github.com/tosiabunio/firefight-port) of the 1996 top-down shooter by Chaos Works.

## What the mod adds

- **High FPS rendering.** Gameplay runs at the display's refresh rate while preserving the original simulation timing.
- **Smooth movement.** Smoother scrolling, camera and object movement, shadows, weather, particles and mission transitions.
- **Widescreen support.** Extended field of view that adapts to modern screen aspect ratios.
- **GPU-accelerated rendering.** Optimized RGB renderer with efficient sprite batching, texture caching and reduced CPU and GPU workload. Indexed rendering and CPU fallback remain available.
- **Sharp pixel art.** Sharp bilinear scaling keeps the original graphics crisp at different screen resolutions.
- **Improved browser experience.** AudioWorklet-based audio and more responsive mission loading.
- **Full-screen startup and skippable intro.** Full-screen desktop startup with the option to skip the introduction.
- **Performance diagnostics.** Built-in FPS counter and CPU/GPU profiling tools.

The mod preserves the original gameplay, mission rules and simulation timing, with automated replay tests to check gameplay consistency.

## Running

- **Web:** [Play Fire Fight – Smooth Mod](https://mrazmichal.github.io/firefight-smooth-mod/) (click to start).
- **Desktop:** build it (below) and run `firefight`. It finds `data/` and `music/` in the repository. Other options: `--data <dir>`, `--music <dir>`, `--pref <dir>`.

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
