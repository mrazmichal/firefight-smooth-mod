# Fire Fight – Smooth Mod

![Fire Fight title screen](docs/screenshots/title.png)

## About the mod

Fire Fight – Smooth Mod is a modified version of the modern [Fire Fight port](https://github.com/tosiabunio/firefight-port), based on the original 1996 top-down shooter by Chaos Works.

The main goal is to make the game feel smoother on modern hardware and displays, with a focus on smoother scrolling, rendering, frame pacing and responsiveness, while preserving the original gameplay, visual identity and simulation timing.

## Play in your browser

[Play Fire Fight – Smooth Mod](https://mrazmichal.github.io/firefight-smooth-mod/)

Smooth scrolling is enabled by default. Choose **Play full screen** to play in full screen.

## What the mod adds

<img src="docs/slimak.gif" alt="Slimak" title="Slimak" width="105" align="right">

- **High FPS rendering.** Gameplay runs at the display's refresh rate while preserving the original simulation timing.
- **Smooth movement.** Smoother scrolling, camera and object movement, shadows, weather, particles and mission transitions.
- **Widescreen support.** Extended field of view that adapts to modern screen aspect ratios.
- **GPU-accelerated rendering.** Optimized RGB renderer with efficient sprite batching, texture caching and reduced CPU and GPU workload. Indexed rendering and CPU fallback remain available.
- **Sharp pixel art.** Sharp bilinear scaling keeps the original graphics crisp at different screen resolutions.
- **Improved browser experience.** AudioWorklet-based audio and more responsive mission loading.
- **Full-screen startup and skippable intro.** Full-screen desktop startup with the option to skip the introduction.
- **Performance diagnostics.** Built-in FPS counter and CPU/GPU profiling tools.

The mod preserves the original gameplay, mission rules and simulation timing, with automated replay tests to check gameplay consistency.

## Running on desktop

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

On touch devices the web page offers Auto (default on every load), Touch or Desktop controls (`?touch=touch` forces touch). Touch uses a 400-pixel-high picture with a width chosen from the landscape viewport at startup (640–708, aligned to four pixels and capped at 16:9; wider displays have side bars), and two equally sized floating circular sticks, 20% larger than the original mobile controls. Touch anywhere on the left or right half of the screen (except HUD and system buttons) to spawn the corresponding stick at the touch point; drag relative to that fixed origin, and release to hide and reset it. Each finger keeps its initial stick even when crossing the screen center. The left stick uses eight equal 45-degree sectors for ship-relative forward/back/strafe and diagonal movement. The right stick selects the desired screen-relative hull heading; the original digital turn actions rotate the ship toward that heading in both single-player and multiplayer. Both sticks have a 12% radial dead zone. Turbo (left) and fire (right) start at 90% of the radius and stop below 80% or on release. No separate BOOST button or Turbo Lock toggle is shown; the desktop Turbo Lock setting does not affect touch. Weapons use the actual hull direction and original keyboard aim assist. The original inertia, turning rate and turbo remain. Older mode-3 recordings remain supported during playback. Tap a weapon slot to select it; tap the left/right third of the original inventory panel to cycle items, or its center to use the selected item. No extra inventory buttons are drawn. Outside missions tap menu items directly (including radio choices and slider tracks). Swipe the mission carousel vertically to browse, tap a mission thumbnail to select it, and tap the selected thumbnail or mission title to start. Network level rows can also be tapped. Navigation buttons remain as a fallback. Fullscreen and landscape locking are best effort. The mobile UI is experimental. Run `node tests/mobile_controls_test.js` for the touch geometry and radial math test.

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

- **Michal Mráz** – Smooth Mod development and improvements.
- **Ma77i7yahu** – original [widescreen implementation](https://github.com/Ma77i7yahu/fire-fight-port-mods), incorporated into Smooth Mod.
- **Maciej Miąsik** – modern [Fire Fight port](https://github.com/tosiabunio/firefight-port).
- **Chaos Works** – original Fire Fight game (1996).

## License

Original contributions and modifications made by Michal Mráz for Fire Fight – Smooth Mod are released under the **Zero-Clause BSD (0BSD)** license, consistent with the licenses of the modern port and widescreen mod.

The original Fire Fight (1996) source code, game assets and soundtrack are excluded from this license. The original Fire Fight comes with **no license**: it is here to preserve the game, and will be taken down if a rights holder asks.

See [LICENSE](LICENSE) for details.

The original documentation is preserved below for reference. Its download links, status information and build instructions refer to the upstream project and may differ from this mod.

---

## Original README

<details>
<summary>Expand the original Fire Fight port README</summary>

# Fire Fight

![Fire Fight title screen](docs/screenshots/title.png)

**Fire Fight** is a top-down shooter for Windows 95, made in 1996 by **Chaos Works**, a studio from Kraków, Poland. Published by Electronic Arts and Epic MegaGames, it was the first Polish game released by **Electronic Arts**.

This repository keeps the game's original source code and data, and ports it to today's tools and systems, Windows, Linux and macOS, thirty years after its release.

<table>
  <tr>
    <td><img src="docs/screenshots/jungle.png" alt="A jungle mission" width="400"><br><sub>Jungle: destroying a communication centre</sub></td>
    <td><img src="docs/screenshots/ice.png" alt="An ice world mission" width="400"><br><sub>Ice: eliminating all resistance</sub></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/station.png" alt="A space station mission" width="400"><br><sub>A space station</sub></td>
    <td><img src="docs/screenshots/wasteland.png" alt="An industrial wasteland mission" width="400"><br><sub>An industrial wasteland</sub></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/briefing.png" alt="The mission screen" width="400"><br><sub>The mission screen</sub></td>
    <td><img src="docs/screenshots/lobby.png" alt="The network game lobby" width="400"><br><sub>Choosing a map for a network game</sub></td>
  </tr>
</table>

## The game

You fly an armed ship over pre-rendered worlds: jungles, ice fields, industrial wastelands and space stations. The campaign has 18 missions across the planets Darius, Jarventia and Ch'ok, putting down uprisings against the Phantom Council. Missions ask for more than shooting: destroying communication centres, collecting containers, capturing enemies, finding secret places.

- Six weapons: vulcan, swarmers, plasma gun, missiles, cannon and grenades, plus items such as shield restores, a cloaking device and mines.
- Spoken radio dialogue during the missions, and a CD soundtrack by Janusz Pelc.
- Network games for up to four players on six maps: *fire fight* (a deathmatch to a kills limit or a time limit) and *base building*.
- Keyboard, mouse steering or a game controller.

## About this repository

Fire Fight was made by Chaos Works, a studio I co-founded; that is why I have the game's source code and data.

Some time ago I tried to find out who holds the rights to the title, without success. The publishing contract was signed by fax, so it had no chance of surviving. The studio has not existed since the late 1990s, Epic has no electronic copy of the contract, and I could not get in touch with Electronic Arts.

Thirty years after the release, I decided, for the sake of game preservation, to use modern AI tools to port the game to current tools and platforms. The port is being written with Claude Code, Anthropic's AI coding assistant, under my direction. It runs the original 1996 code with as few changes as possible, and checks itself against the original: the attract-mode demos recorded in 1996 replay in perfect sync on every platform.

If you hold rights to Fire Fight and object to this repository, write to me at **maciek@miasik.net** and I will take the material down.

*Maciej Miąsik*

## Status

- **Single player** works: graphics, sound, the soundtrack, keyboard, mouse and game controllers.
- **Network play** works on a local network, and through a relay server, which browsers can join too. There is no public relay server yet.
- **In a web browser**, single player works too, so far tried in Chrome and Safari (see [Download](#in-a-web-browser)).
- **Not yet:** in-game menus for key bindings and network games (the original had a separate launcher for these).

The port's progress, and how it was done, is in [`docs/porting.md`](docs/porting.md).

## Download

Ready-made packages for Windows, Linux and macOS are on the [Releases](https://github.com/tosiabunio/firefight-port/releases) page, from version 0.7.0. Each holds the game, its data and the soundtrack, about 260 MB.

- **Windows 10 or 11 (64-bit):** unzip and run `firefight.exe`. Windows may warn about an unrecognised app: choose *More info*, then *Run anyway*.
- **Linux (64-bit, glibc 2.39 or newer: Ubuntu 24.04, Fedora 40 and later):** unpack and run `./firefight`.
- **macOS 11 or newer, Apple Silicon:** open the disk image and drag *Fire Fight* to *Applications*. The app is not notarised, so the first time macOS refuses to open it; allow it in *System Settings → Privacy & Security* (*Open Anyway*).

### In a web browser

Play at [tosiabunio.github.io/firefight-port](https://tosiabunio.github.io/firefight-port/), with nothing to install. It runs best in Chrome or Edge 137, Firefox 153 or Safari 27, or newer. Older browsers, back to Chrome 95, Firefox 100 and Safari 15.2, get a fallback version of the game (see below). The first visit downloads about 50 MB; the soundtrack comes in the background, so the game can start before all of it has arrived.

The web version is new. It runs the same code as the desktop version, built as WebAssembly.

- **Works, tried in Chrome and Safari 27 on macOS:**
  - the title sequence, the attract-mode demos and the first mission;
  - the keyboard and mouse steering;
  - the sound and the soundtrack;
  - the in-game menus;
  - saving: the browser keeps the settings and the pilots between visits;
  - the recorded demos replay in perfect sync, as they do on the desktop.
- **The fallback for older browsers** is built with Asyncify instead of JSPI; its game file is 2.5 MB instead of 1.8 MB. Tried in Chrome, where `?asyncify` forces it:
  - the title, the first mission, ending a mission with its end screens, and quitting work;
  - the recorded demos replay in perfect sync;
  - it keeps up with a 120 Hz display, with room to spare for the game's 30 frames a second.

  It has not been tried in an older browser yet.
- **Not checked yet:** game controllers, and Firefox.
- **Network play** works through a relay server (see [Network play](#network-play)), with the browser hosting or joining; tried against a desktop player in Chrome. There is no public relay server yet.

In a browser:
- The game pauses while its tab or window is not in front, as the desktop version pauses when its window loses the focus.
- While the game runs, closing or reloading the page asks for confirmation. On Windows and Linux, Ctrl+W closes a tab, and Ctrl is the secondary fire key.
- To quit, use the menu: Esc, then *Mission*, *Quit Game*. On macOS, Cmd+Q quits the browser itself.
- The settings and pilots are stored by the browser for this site, so clearing the site's data removes them.
- Options go in the address: `?stretch` shows the picture at 4:3, `?demo=level1` plays one recorded demo, and `?asyncify` picks the fallback version.

## Building from source

The repository contains everything the game needs, including its data and soundtrack.

**You need** CMake 3.25 or newer, Ninja, a C++17 compiler, and [vcpkg](https://github.com/microsoft/vcpkg) with the `VCPKG_ROOT` environment variable pointing at it. vcpkg builds SDL2, SDL2_mixer and ENet on the first configure, which takes a few minutes.

- **Windows:** Visual Studio 2022 or its Build Tools, with the *Desktop development with C++* workload. It includes CMake, Ninja and vcpkg. Build from an *x64 Developer PowerShell*; `VCPKG_ROOT` can be the bundled `…\Microsoft Visual Studio\2022\<edition>\VC\vcpkg`.
- **Linux:** GCC or Clang, `ninja-build`, and the X11, Wayland and audio development packages SDL needs. The CI workflow (`.github/workflows/ci.yml`) has the exact package list for Ubuntu.
- **macOS (Apple Silicon):** the Xcode Command Line Tools and `brew install cmake ninja pkg-config autoconf automake libtool`.

```sh
git clone https://github.com/tosiabunio/firefight-port.git
cd firefight-port
cmake --preset linux-gcc                 # or windows-msvc, linux-clang, macos-clang
cmake --build --preset linux-gcc-release
```

Then run the game:

| System | Command |
|---|---|
| Windows | `build\windows-msvc\source\Release\firefight.exe` |
| Linux | `build/linux-gcc/source/Release/firefight` |
| macOS | `build/macos-clang/source/Release/firefight` |

The game finds its data and soundtrack in the repository by itself. Useful options:

- `--fullscreen`: full screen. Without it the game runs in a resizable window.
- `--stretch`: show the 640×400 picture at 4:3, as on a 1996 monitor, instead of square pixels.
- `--data <dir>`, `--music <dir>`: the game data and the soundtrack, if you move them.
- `--pref <dir>`: where settings, pilots, the log and screenshots go. By default that is the system's per-user application data folder.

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

The original game, as listed in its end credits:

| Chaos Works | |
|---|---|
| Game Designer | Janusz Pelc |
| Graphic Artists | Rafal Trznadel, Michal Doniec |
| Lead Software Engineer | Janusz Pelc |
| Engine Programmers | Marek Sobol, Maciej Miasik |
| Game Programmers | Pawel Loj, Grzegorz Kunstman |
| Level Designers | Michal Doniec, Rafal Trznadel |
| Music | Janusz Pelc |
| Voices | Chris Minkiewicz, Matt Payne, Michael Paschal, Steve Greber |
| Voice Engineer | Wojciech Kus |
| Sound Editor | Maciej Miasik |
| Product Manager | Slawomir Puchalski |
| Special Thanks To | Marek Surowka, PC Duo Computers |

<details>
<summary>Electronic Arts and Epic MegaGames</summary>

| Electronic Arts | |
|---|---|
| Vice President of High Score Entertainment | Scott Orr |
| Executive Producer | Michael Pole |
| Producer | Happy Keller |
| Associate Producer | Tony Iuppa |
| Assistant Producers | Eric DeSantis, John Melchior, Michael Williams |
| Technical Director | Ken Zarifes |
| Audio Specialist | David Whittaker |
| Story | Eric DeSantis, John Melchior, Andrea Engstrom |
| Additional Artwork | Eric DeSantis |
| Product Manager | Albert Penello |
| Public Relations | Fiona Murphy |
| Documentation | Andrea Engstrom, Paul Armatta |
| Product Testing | Chris Bennett, Jim Donovan, Nate Wright, Dan Caraballo |
| Special Thanks To | Audrey Gustafson, Margaret Foley, Billy Schmitt |

| Epic MegaGames | |
|---|---|
| Marketing | Mark Rein |
| Producer | Doug Gibson |
| Computer Voice | Dianne Nola |
| Voice Engineer | Robert Allen |

</details>

The port: Maciej Miąsik, with Claude Code (2026).

## License

- **The code written for the port** (2026 onwards) is under the [0BSD license](LICENSE): use it for anything, no conditions.
- **The original Fire Fight** (the 1996 source code, data and soundtrack) is © 1996 Chaos Works, Electronic Arts and Epic MegaGames, as the game's own notice says. It comes with **no license**: it is here to preserve the game, and will be taken down if a rights holder asks (see [About this repository](#about-this-repository)).

</details>
