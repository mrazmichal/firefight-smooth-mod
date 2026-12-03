# Cleanup plan for `final`

Goal: remove what `final` no longer uses (zoom, Native CPU, expanded roots, CPU
fractional oracle, test-only switches) without changing behaviour. Checked
against `final` at `70e9519` (2026-12-03).

## Rules for every step

- Branch `final-cleanup` from `final`; one step = one or a few small commits.
- **No golden file may change** (`tests/golden/*`, `tests/demos/*.rec`). A
  changed hash or a demo out of sync means stop and report, not re-record.
- Pass/fail is CI (Windows, Linux, Emscripten: `demo_*`, `golden_*`, `wide_*`,
  `scale*`, `golden_title`, `sprite_build`, `input_play`, `net_*`, `gpu_gl`,
  `gpu_geometry`). Push, wait for green, then the next step.
- After steps 2, 3 and 5: Branch Web Build and a short playtest by Michal
  (mission 1, widescreen, smooth=2). No full CI just for the web.
- Before each removal grep for callers; if a "dead" item turns out to be
  reachable, stop and describe it (Sonnet), don't rewrite around it.
- When done and Michal agrees: `git merge --ff-only` into `final`.

## Important: what stays

The CPU path is not only "Native CPU". `CpuBackend` with the integer legacy
walker (`executeLegacySprite`) draws the collision screens, headless runs (all
golden hashes come from it) and the SDL fallback when GL fails. So the
`Backend` interface, `CpuBackend` (integer part), `ScopedRenderTarget` and
`executeScreenCommand` stay. Only the fractional/CPU-oracle and zoom parts go.

## Steps

| # | What | Files | ~Lines | Risk |
|---|---|---|---|---|
| 1 | Dead switches and stubs | see below | 100–150 | low |
| 2 | Zoom | `1sp_viewport.h`, `1sp_gpu_backend.h`, `1sp_gpu_geometry.h`, `gpu_geometry_test.cpp` | 250–350 | low–medium |
| 3 | Expanded root / `visual_offset` | `1sp.h`, `1sp_scr1.cpp`, `neutral.cpp`, `my.cpp`, `myweap.cpp`, `1sp_gpu_backend.h` | 150–250 | medium |
| 4 | CPU fractional oracle | `1sp_render.h`, `gpu_gl_test.cpp` | 900–1400 | low (prod), test coverage drops |
| 5 | Duplicate position math | `1sp_visual_phase.h`, `1sp_gpu_geometry.h`, `1sp_gpu_terrain_math.h` | 80–150 | **high** |
| 6 | Optional: slim `Authority`/`Role` | `1sp_render.h`, `1sp_gpu_backend.h`, `1sp_vdrv.cpp` | 50–150 | medium |

Total about 1.5–2.4k lines, of which production code about 600–1000; the rest is
tests. That is a bit below the earlier 2–3k estimate, because the CPU backend
must stay.

### 1. Dead switches and stubs (Haiku/Sonnet)
- `mission_render_every` (`game/game.cpp:441`) and the `separation_*` tests
  (`source/CMakeLists.txt` ~423–440). Default is 1, so play is unchanged.
- `FF_GPU_ZOOM_REPLAY_TEST` option (`source/CMakeLists.txt:76–79`).
- `ff_render::tryGpuSprite` (`1sp_render.cpp`, declaration at the end of
  `1sp_render.h`): no callers.
- `vd_validate_native_cpu_config` (`1sp_vide.h:6` and its definition) if it
  has no callers.
- Literal leftovers: `|| false` (`neutral.cpp:1248`), `&& !false`
  (`my.cpp:2681`).
- Check: build + CI green; the test list shrinks only by `separation_*`.

### 2. Zoom (Sonnet)
Zoom is fixed at 100 % in `final` (`NativeCommandBackend::zoom_=100`, "no
runtime zoom configuration is wired here").
- `1sp_viewport.h`: `ZoomOrigin`/`zoom_origin`, `ZoomExtent`/`zoom_extent`,
  `ZoomPicture`/`zoom_picture`, `project_zoom_edge`, `unproject_zoom_edge`,
  `input_zoom_percent` → remove; the 100 % case is identity, so inline it.
- `1sp_gpu_backend.h`: `zoom` parameters of the projection (~128–163),
  `zoom_`, `ProjectionScope` zoom argument, `ExpandedWorldScope` (~678–730).
- `1sp_gpu_geometry.h`: `centered_world_transform(..., percent)` → no percent.
- `gpu_geometry_test.cpp`: drop zoom cases (≈30 hits on zoom/cpu/oracle).
- `world.cpp:69`: comment only.
- Check: CI; `gpu_gl` and `gpu_geometry` green; web playtest.

### 3. Expanded root / `visual_offset` (Sonnet)
`Screen::visual_offset_x/y` is never set non-zero on `screen` (only reset in
`1sp_scr1.cpp:518`; `neutral.cpp:1023` sets it on a local `clip` inside a
branch guarded by `screen.visual_offset_*`, so also dead).
- Remove the field (`1sp.h:219`), its use in `1sp_scr1.cpp:454–455`, and the
  dead branches in `neutral.cpp` (12, 885, 1012–1024, 1248, 1693),
  `my.cpp:2681`, `myweap.cpp:465`, and `expandedWorldRoot`/`expanded_` in
  `1sp_gpu_backend.h`.
- Not to confuse: `Clouds::visual_offsets` in `neutral.cpp` (1590–1680) is the
  live per-cloud shift, it stays.
- Check: CI (`wide_*`, `scale3_*`, `golden_*`); web playtest (clouds, fog,
  shadows, radar).

### 4. CPU fractional oracle (Sonnet)
`Command::cpuFractionalGeometry` is set by no production code; the CPU
fractional rasterizer exists only as a reference for tests.
- `1sp_render.h` ~207–425: `fractionalBounds`, `executeFractionalShadow`,
  `…Sprite`, `…Primitive`, `…Copy`, `…SampledEffect`, and the fractional
  branch in `CpuBackend::execute`. Keep `fillRows` if the integer path uses it.
- `Queue` (~194–205): remove if unused outside tests.
- `gpu_gl_test.cpp` (2053 lines): remove the cases that compare GPU output to
  the CPU fractional oracle. Keep GL setup, resource lifetime/authority checks,
  K=1 parity against the legacy integer walker and command validation.
- Coverage note: the GPU fractional path is then covered by the replays
  (simulation) and by Michal's eye (picture), not pixel-wise. If that is not
  enough, add one GPU capture hash test instead (a separate decision).
- Check: CI; `gpu_gl` + `gpu_gl_es` green.

### 5. Duplicate position math (Opus review of the diff, Sonnet implements)
`1sp_visual_phase.h` (CPU side, used by `1sp_scr1.cpp` and `game/smooth.cpp`)
and `1sp_gpu_geometry.h` / `1sp_gpu_terrain_math.h` (GPU side) both turn 16.16
positions and the camera into picture pixels.
- First, without changing code, list each pair of functions and decide if they
  are the same formula (same rounding, same int/double, same half-pixel
  convention). Only exact duplicates get merged; anything that differs even in
  rounding stays and is noted in the commit.
- Merge one pair per commit: the GPU side calls the shared function in
  `1sp_visual_phase.h`, then delete the copy.
- Risk: a 1 px or sub-pixel shift is invisible in replays and hashes (they run
  K=1, `--fast`). So: Branch Web Build after each pair + Michal's short look at
  terrain, sprites and the ship edge while scrolling. If unsure, skip the pair.

### 6. Optional: slim `Authority`/`Role` (Sonnet, only if 1–5 are green)
`Role::synchronized` and `Authority::both` (`setGpuBytes`, sync paths in
`1sp_render.h` ~60–92) serve CPU/GPU sharing of one surface, which `final`
probably no longer does. Grep callers; if none outside tests, drop them.
Otherwise leave it, it is small.

## Not in scope
- `1sp_gl.cpp` (1368 lines) and the shaders: live code.
- `1sp_gpu_cache.h`, `1sp_gpu_rle.h`, `1sp_gpu_effects.h`: live GPU path.
- Any change to the simulation, timing or the fallback logic.
