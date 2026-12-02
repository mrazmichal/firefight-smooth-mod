# CLAUDE.md

Short guidance loaded into every session. Rules and workflow: [AGENTS.md](AGENTS.md). Historical status in docs is context, not proof; current source and the ledger win.

## Where things are

- `source/game/`: game code and simulation. `source/engine/<module>/`: engine modules; `source/engine/1sp/`: video, renderer, GL.
- `data/`, `music/`: byte-exact original data, never reformat.
- `tests/golden/`: golden hashes and demos; don't change without approval.
- `.github/workflows/`: CI (commit tags in AGENTS.md "CI").
- `implementation_plan.md`: live ledger. `merge_plan.md`: donor strategy. `docs/playtest-checklists.md`: C/D/E playtests.
- `docs/claude-reference.md`: full technical reference (build, engine, game, data); read the section for the subsystem you touch. `docs/README.md`: doc index.
- `/mnt/project-files/analysis/` (project folder, outside the repo): handoff notes and analyses. `prompts/`: prompts. Skills in `.claude/skills/`: `replay-diff`, `ci-artifacts`, `playtest`, `handoff`.

## What this is

Porting basis for **Fire Fight** (Chaos Works, 1996), a Win95/DirectX top-down shooter, moved to SDL2 + CMake for modern tools and other OSes. It holds the original v1.1 game and engine source (v1.1 only; the retail 1.2 differs only in executables, don't reproduce 1.2 behaviour), the game data with hires art, and the CD soundtrack as FLAC.

- Status: phases 1–6 and 9 (WebAssembly build) done; now CPU/GPU integration (`cpuGpuIntegrationMerge`), see the ledger.
- The original archive (1.1 exe, sprite caches, disassembly) exists only on the Windows PC. Without it, don't guess its contents: see [docs/original-archive.md](docs/original-archive.md) ("Working without the archive"). Mac checks: [docs/macos.md](docs/macos.md). Port plan and phase order: [docs/porting-plan.md](docs/porting-plan.md). Level format: [docs/level-format.md](docs/level-format.md).

## Build and test (summary)

- CMake ≥ 3.25 presets (`windows-msvc`, `linux-gcc`, `linux-clang`, `macos-clang`, `node-emscripten`, `web-emscripten`), Ninja Multi-Config, vcpkg manifest mode (`VCPKG_ROOT` set). Emscripten presets need only the SDK (`EMSDK`), CMake and Ninja.
- Build presets `<preset>-debug` / `<preset>-release`. All-in-one: `cmake --workflow --preset <preset>`. Single test: `ctest --preset <preset>-debug -R <name>`.
- Test names: `smoke`, `headless_run`, `golden_title`, `sprite_build`, `data_files`, `crt_vectors`, `demo_<name>`, `scale2_title`, `scale3_title`, `scale3_<demo>`, `wide_<name>`, `golden_<name>`, `sound_play`, `net_play`, `net_lan`, `net_relay`, `input_play`. Details and regeneration rules: [docs/claude-reference.md](docs/claude-reference.md) ("Build").
- Windows here: MSVC is not on `PATH`; use an x64 Developer PowerShell or `vcvars64.bat` first.
- CI runs the workflow presets; `pages.yml` publishes the browser build. Documentation-only changes are ignored by CI filters; don't trigger builds for docs.

## Always-on code rules

- **Determinism:** in simulation code use `RAND` (`Rand::rand(FILE_LINE)`), never `rand()` or wall-clock time. Use `msvc4_qsort` for any new sort whose keys can tie. Simulation is 33 ms ticks; don't change RNG, collisions, input assignment, demos or network behaviour.
- **Stale memory:** every `delete` of a game object calls `Stale_memory::object_deleted` first. To destroy an object, call `KILLME`, never `delete`. If an object class layout changes, regenerate `stale_gen.cpp` with `tools/layout/stale_memory.py`.
- **Allocation:** `NEW(Type(...), owner)` / `Heap_object`, or `FastAlloc` for game objects (`_DEBUG` makes global `operator new` fail).
- **Demos are regression tests:** `data/demo/*.rec` replay must stay in sync; `Game::DEMOVERSION` must match. A deliberate simulation change means re-recording the golden demos.
- **Asyncify (web build):** never suspend inside a `catch` block, nor in code the compiler places there. Handlers only note what happened; the work runs in `Game::play_mission` / `Game::play`. Debug traps on a violation, Release misbehaves silently.
- **Data is byte-exact:** never re-encode or reformat `data/` or `music/` (CP852, CRLF; the fonts index glyphs by byte). Keep manifests' `lores`/`lsource` lines. Code opens data only by logical name.
- **Port changes to original code** stay minimal and carry a short `// was ...` or `// MSVC 4 ...` comment. Pristine original: `d73171a`.
- **Palette index 255 is the transparent key colour.** Sprite and palette tables are built in memory from the FLC masters; nothing is written to `data/`.
- **Diagnostics:** `cwdiags=extended` in the environment enables the debug switches (`check`, `debugkeys`, `syncfail`, ...). Details: [docs/claude-reference.md](docs/claude-reference.md) ("Game").
- **Lowercase** new file names. New code is 0BSD; the original 1996 code, data and music are unlicensed and kept for preservation.

## Integration

Scheduling, claims and verification: AGENTS.md and the ledger.
