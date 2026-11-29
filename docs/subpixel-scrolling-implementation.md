# Implementation checklist

Companion to [design](subpixel-scrolling-plan.md). Production requires independently sampled parallax layers and original palette effects. A global framebuffer offset is not the final feature.

1. Implement pure coordinate and indexed color operation primitives; add tests independent of game dependencies.
2. Expose per-plane residuals from the prepared visual camera; preserve legacy rendering when disabled.
3. Capture ordered draws, including source-remapping tools, destination-remapping tools, both transparency table orientations, shape-copy, rectangles, font and direct writes. Restrict capture to the display screen, not collision/temporary screens. Preserve legacy zero-count blitter behavior in reference tests; do not introduce unsafe out-of-bounds access in new code.
4. Implement GPU indexed composition at a finer sample grid, with explicit coverage, original draw ordering, safe read/write targets and RGB reconstruction. Validate using synthetic scenes before enabling in missions.
5. Integrate world layers, independently moving objects, special backdrop/fog/clouds, fixed UI and anchored markers; implement guard pixels and reset state.
6. Add opt-in configuration, backend fallback and documentation; run deterministic demo/golden/network tests and GL/WebGL visual/performance checks. Do not change default before all acceptance criteria are satisfied.

Verified low-level operations in 1sp_asm.cpp: Op_tool maps source; Op_shtool maps destination; Op_tr70 uses tsp[source*256+destination]; Op_tr30 reverses the axes; Op_shcopy reads another screen. A generic alpha blend is not equivalent.

## Current implementation (experimental, opt-in)

- [x] Fixed-point camera residuals, independent layer phases, object and marker anchors, backdrop/fog/cloud offsets.
- [x] Ordered capture of RLE sprites (including both LUT orientations), tools, rectangles, dots, copies, glyphs and clear operations.
- [x] Legacy integer replay and per-frame byte comparison; mismatch, unsupported source copy, invalid command or resource limits select the unchanged legacy image.
- [x] Tile-binned ordered GL 3.3 / ES 3.0 compositor. It composes indexed samples on a 4x source-pixel grid, then bilinearly reconstructs RGB in a single fragment pass. It does not interpolate palette indices.
- [x] Opt-in setting and command-line override `subpixel=1`; GL only, disabled with smooth=0, headless or untimed/fast. No change to default rendering. Logs report capture success, fallback and GPU activation.
- [x] CTest reference vectors: phases, LUT orientation, chained effects, independent offsets, RLE mirroring and coverage, copy/font, tile order and mismatch fallback.
- [ ] Full game build and regression suite on supported platforms.
- [ ] Real mission GL/WebGL validation, including guard pixels, special draw paths, capture success rate, UI and palette effects.
- [ ] Performance profiling, optimization and comparison with existing scale=2/3 renderer; consider separate finer-grid render target to avoid repeated sample work.
- [ ] Verify SDL parity or retain documented legacy fallback; production acceptance and default rollout.

## Reproduction and checks

Run a normal mission or a demo with the engine switches `smooth=2 gl=1 subpixel=1 scale=1`; compare with `subpixel=0`. For example, with a normal build and data available: `firefight --data data --demo level1 smooth=2 gl=1 subpixel=1 scale=1`. Look for both "ordered draw capture matches" and "ordered GPU composition active" in the logs. A fallback is not a successful visual validation. The original software path still runs to provide an oracle and screenshot image; screenshot captures retain legacy semantics.

Standalone reference tests compiled locally with GCC C++17, warnings, AddressSanitizer and UndefinedBehaviorSanitizer; passed on the reference implementation at commit 89605eb. The shader at that commit was also compiled and rendered in Mesa desktop OpenGL and OpenGL ES contexts; a synthetic scene of 8,192 output pixels per context matched CPU reference colors exactly, including independent phases, both transparency orientations, shadow/source tools and coverage. This is software GL verification, not a game/hardware performance benchmark. Full checkout was unavailable in the local execution environment (GitHub DNS/network access); GitHub Actions runs on branch pushes.

The prototype intentionally keeps CPU legacy drawing and replay in parallel. Its cost is not known and it should not be enabled by default. It records un-clipped sprite coverage up to a two-pixel guard at the root; full level-gather coverage, direct writes and display-dependent reads still require mission validation. A finite 4x sampling grid approximates continuous coverage and is not an exact analytic area integrator. A matching integer framebuffer is a useful safety check, not proof of fractional correctness for all possible scene operations. Do not call this production-complete until the remaining gates pass.

## CI and mission diagnostics

CI for 6bddb8c: Linux GCC, Linux Clang and Node/Emscripten (including browser build) passed. Windows built Debug and Release and passed the new subpixel vectors; its Debug suite passed 65/66 tests, with existing wide_level3 timing out at 300 s. This is not a compiler error; cause of the timeout is not established. Do not change the golden tests or timeout merely to hide it.

The mission renderer now reports attempted, matched, presented and fallback frame counts. A graphics smoke test must require actual GPU presentation rather than merely a successful process exit. The separate opt-in CI smoke test uses software Mesa under Xvfb; it is not a hardware performance benchmark.

The GL mission smoke is now wired into a separate Linux GCC Release CI job, using Xvfb and Mesa. It publishes the full diagnostic log even on failure, and prints the capture/presentation ratio. The initial minimum of ten GPU frames is a smoke gate, not production acceptance; later raise it after real mission fallback causes are understood. The separate job does not depend on the full regression matrix finishing.

## First real mission result and sprite storage optimization

CI run 46282589038, job subpixel-gl: 343 attempted frames, 133 matched and presented, 210 fallbacks (38.8% GPU presentation). The first reported fallback reason was sprite capture budget. The initial smoke gate passed, but this is unacceptable for production. Linux GCC and Clang passed as well. Other platform jobs were still running at inspection.

The capture now interns identical decoded coverage/index bitmaps within each frame by content hash plus exact equality, independent of draw position, transform, effect table or sprite pointer. This preserves mutations and ordering; collisions cannot alias different content. Commands reuse bitmap offsets and logs include peak stored pixels and reuse counts. The 8 Mi-entry budget is unchanged. Tests include pointer reuse with mutated definitions. Effectiveness must be measured in the next GL job; no claim that every fallback is fixed yet.

## Second mission result and expanded acceptance gate

CI run 46284894719 at 56968ab passed every job, including Windows, both Linux compilers, Emscripten and the GL mission. Level1 captured and presented 144/144 frames with zero fallback, 15,876 bitmap reuses and 4,300,307 peak stored pixels. The number of frames differs from the earlier time-limited run, so the ratio is not a throughput benchmark. The next CI checks level1–4 individually and requires 100% GPU presentation with consistent counters and at least ten presented frames each. This is still a time-limited software GL test, not complete replay or hardware performance acceptance.
