# Fire Fight – Smooth Mod

![Fire Fight title screen](docs/screenshots/title.png)

A modified version of the [Fire Fight port](https://github.com/tosiabunio/firefight-port) of the 1996 top-down shooter by Chaos Works. The game rules and the simulation (30.3 steps a second) are unchanged; recorded demos replay in sync. What the mod changes is how the game is drawn:

- **GPU rendering** (OpenGL 3.3 on the desktop, WebGL 2 in a browser). If OpenGL can't start, the game falls back to the original CPU drawing and the SDL renderer.
- **Scrolling.** Each simulation step draws one frame from its current state, with objects anchored to the ground (the camera is rounded once).
- **Widescreen.** The picture takes the screen's aspect ratio at a height of 400 pixels.
- **Whole-number scaling** to fit the window, and a picture that fills the screen (sharp bilinear).
- **Simulation-paced gameplay rendering** at about 30.3 frames per second. The ` key (left of 1) shows an FPS counter.
- **Full screen** on the desktop.

There are no settings for these; they are always on.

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
| Esc | Menu: display, sound and music volume, controls |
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

In a browser the same goes in the address: `?host=2&relay=relay.example.com`, or `?join=K7M3QX&relay=relay.example.com`. Browsers and desktop players can share a game. This is new: there is no public relay server yet, so for now it needs one you run yourself, behind TLS for browsers (see [`docs/porting.md`](docs/porting.md)).

What has been tried so far, all on one computer with a local relay:
- a browser (Chrome) and a desktop game played a deathmatch in sync, with the browser hosting and with it joining;
- two desktop games played one in real time, and the automated tests play one through a relay on Windows, Linux and macOS.

Over the internet, with real distances between the players, it has not been tried yet. The game also still waits for every player's input each frame, as it did on a 1996 LAN, so long round trips will slow it down until a delay setting for internet play is added.

## Credits

- The Smooth Mod: Michal Mráz.
- The original widescreen implementation: Ma77i7yahu ([fire-fight-port-mods](https://github.com/Ma77i7yahu/fire-fight-port-mods)).
- The port: Maciej Miąsik ([tosiabunio/firefight-port](https://github.com/tosiabunio/firefight-port)).
- The game: Chaos Works, Electronic Arts and Epic MegaGames (1996). Full credits are in the upstream README.

## License

- **The code written for the port and the mod** is under the [0BSD license](LICENSE).
- **The original Fire Fight** (the 1996 source code, data and soundtrack) is © 1996 Chaos Works, Electronic Arts and Epic MegaGames. It comes with **no license**: it is here to preserve the game, and will be taken down if a rights holder asks.
