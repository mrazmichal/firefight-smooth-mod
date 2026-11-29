# GPU Conversion 10 — verification checkpoint

Base: `ac07d8bae4856c70eae36f74dd807ac45a1551e8` (feature/gpu-renderer).
No golden hashes or production renderer files changed.

## Baseline status

NOT RUN locally: the execution environment cannot resolve github.com and has no checked-out game or SDL development environment. Base CI run [46280090057](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46280090057) was in progress at inspection. Historical documentation reports eight original and four port demos in sync on desktop and Node; this is not a new baseline measurement. No hardware performance numbers are claimed.

On a configured development machine, first check out the base SHA separately and run:

    cmake --workflow --preset linux-gcc
    ctest --preset linux-gcc-release --output-on-failure --output-junit baseline.xml
    cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON
    cmake --build --preset linux-gcc-release --target gpu_gl_test
    xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_gl$' --output-on-failure

Repeat using windows-msvc, macos-clang, linux-clang and node-emscripten as available; Node is CPU only. Software Mesa is correctness evidence, not physical GPU performance. Original executable/archive comparisons require the Windows archive; committed golden files are the portable oracle.

## Inventory and execution

Existing CTest: golden_title, scale2/3_title, sprite_build, data_files, crt_vectors, input_play, sound_play, headless_run, eight demo_* and four golden_*; wide_* for all twelve, scale3_* for four, separation_0/10_* for all twelve; net_play/net_lan/net_relay; gpu_rle, gpu_geometry, gpu_cache, optional gpu_gl (synthetic GL, not gameplay).

New standard-library runner:

    python3 tests/renderer_verify.py selftest
    python3 tests/renderer_verify.py cpu --exe /absolute/path/to/firefight --out results/cpu
    python3 tests/renderer_verify.py matrix > matrix.json
    python3 tests/renderer_verify.py compare --cpu-trace cpu.json --gpu-trace gpu.json --out results/parity

CPU runner checks exit status and full-demo sync markers, stores logs and repeats process timing at least three times. Process time includes loading and is NOT frame time; headless fill is not a presentation test. Output directory must be fresh. The matrix is a planned drawable-size/settings matrix, not proof the settings were applied. CTest registers the runner self-test if Python is present. The existing CI workflow runs CTest.

## Final instrumentation adapter contract (proposed, not wired)

Export one JSON trace per run from actual backend instrumentation, not from requested settings. Top-level actual_backend (cpu/gpu), fallback (boolean), strict (boolean), gpu_gameplay (boolean), hardware (object: CPU/GPU/driver/OS/browser/build identity), conditions (object identical for paired runs: demo/input hash, seed, viewport, actual drawable size, scale, smooth, fill, cadence, mode parity/smooth, vsync, warmup, tick range, build configuration). frames is an ordered array with tick, checksum, frame_ms and optional simulation_ms, cpu_render_ms, gpu_render_ms, present_ms, vsync_ms. This first adapter expects one sampled frame per increasing tick; high-refresh interpolation traces require a separate frame sequence with tick plus fraction. Missing phase timings remain null, not zero. All GPU frames must include nonnegative per-frame uploaded_bytes, readback_bytes, copied_bytes, draw_calls, whole_frame_uploads, whole_frame_readbacks, atlas_misses, dropped_frames. Capture runs are separate from steady-state transfer gate; explicit screenshot/debug readback exceptions must not contaminate benchmarks. captures maps fixed tick/fraction identifiers to indexed_sha256 and rgba_sha256 computed on canonical tightly packed top-down bytes; include dimensions and palette/gamma in conditions. Exact parity checks both; smooth mode requires separate visual validation and does not return pass.

GPU adapter missing today. compare without traces returns unavailable (77); supplied malformed/fallback traces fail. It is a validator, not a GPU launch mechanism. Backend code must provide strict selection and reliable actual-backend evidence; never infer GPU gameplay from gl=1. Add real runner once R8/R9 hooks land.

## Benchmark protocol and remaining gates

Use same executable/configuration, recordings, settings and hardware; CPU+GL versus GPU+GL, optionally CPU+SDL. Run at least three independent repetitions with warmup excluded, equal measured ticks, actual 1080p/1440p/4K drawables, and separate vsync-on/off runs. Record individual run medians/p95/p99 (nearest rank tails), not FPS averages. Collect title, busy mission, effect-heavy mission, scrolling/wide; asynchronous GPU queries only, discard disjoint samples, never label submission time GPU time. Record memory, atlas misses, transfer counters and dropped frames; report hardware, driver and refresh rate. No thresholds until real baseline.

Pending: launch adapter, actual viewport/fill/resize/fullscreen coverage, raw capture producer, high-refresh fractional motion (fixed camera moving sprite, fixed sprite moving camera, terrain/parallax wrap and seams, stationary stability; equal tick/fraction, crisp palette and silhouettes), desktop real GL gameplay, browser Chrome/Firefox/Safari JSPI/Asyncify smoke (click Play, observe first frame, replay level1 to normal exit, fail console errors/context fallback), mixed CPU/GPU LAN and relay with existing input scripts, browser relay both host directions, context loss and strict unavailable behavior. Existing LAN/relay remain unchanged. These are outstanding, not passing.

After integrating R1–R9, wire adapters to actual renderer, add strict GPU CTest and browser automation, execute the full matrix and publish raw logs/trace reports. Keep legacy parity and smooth visual acceptance distinct. Do not merge or enable auto default before section 11 gates.

## Continuation checkpoint

Base CI job results: linux-gcc, linux-clang and node-emscripten Debug/Release workflows succeeded; Windows was still running; macOS not scheduled. Browser build succeeded. The separate Mesa step failed; inspection found the inherited CI shell command had an unterminated quoted regex and duplicated workflow steps. R10 repairs this command and removes duplicate steps, without claiming the GL test itself passes. CTest logs are now uploaded.

New desktop smoke (strict **presentation GL**, not gameplay GPU): enable FF_GPU_GL_TEST and run renderer_desktop_smoke under a real display or xvfb. New browser smoke requires Playwright Python and installed browser engines, plus the existing web build served locally:

    python -m pip install playwright
    python -m playwright install chromium firefox webkit
    python -m http.server 8000 -d build/web-emscripten/web/Release
    python tests/renderer_smoke.py browser --url http://localhost:8000 --engine chromium --asyncify
    python tests/renderer_smoke.py browser --url http://localhost:8000 --engine chromium

Repeat with firefox/webkit (Playwright WebKit is not Safari). JSPI absence returns 77. Both smoke paths require full replay and GL presentation log evidence, not final GPU gameplay. Browser smoke is manual opt-in and not yet executed. Desktop smoke is wired into Linux CI. New renderer_net_lan and renderer_net_relay vary CPU peer scale/smooth/widescreen; these do not test mixed GPU peers yet. Trace comparison now requires matching hardware and explicit conditions/tick bounds. CPU repetitions use separate preference directories. No local build available; new tests await CI.

## Third checkpoint: adapter and image fixtures

The benchmark launcher now accepts a backend-supplied executable adapter rather than inventing unsupported game flags. Adapter capability handshake and CLI are documented in tests/renderer_benchmark.py. It alternates CPU/GPU order, requires at least three independent runs, checks actual conditions, preserves traces/logs and reports per-run median/p95/p99 plus GPU counter totals. No adapter exists in the current game. Run without --adapter to produce explicit unavailable status (77); use a conditions JSON matching the trace schema above. The adapter must emit actual measured conditions and separate capture operations from steady-state counters.

    python tests/renderer_benchmark.py --conditions conditions.json --adapter /path/to/adapter --out results/pair

The raw image comparison utility supports exact indexed and RGBA comparisons with mismatch counts and first differing coordinates. A 32x16 synthetic fixture exercises quarter-texel sprite and camera translation and stationary stability at four drawable pixels per source texel. It is an oracle, not a GPU capture generator. Implement fixture rendering in the backend and write sprite-0.idx ... sprite-4.idx, camera-0.idx ... camera-4.idx, stationary-0.idx ... stationary-4.idx; compare:

    python tests/renderer_visual.py motion --folder actual-captures
    python tests/renderer_visual.py compare --cpu cpu.rgba --gpu gpu.rgba --width 1920 --height 1080 --channels 4

Do not use generated expected fixtures as actual backend output. Terrain wrap, parallax, real sprite assets and multiple refresh rates still require integrated renderer instrumentation. CTest runs the synthetic oracle self-test only. Previous CI run 46281957374 was in progress at inspection; no new runtime results claimed.

## Fourth checkpoint: negative tests and provenance

Base CI completed: Windows MSVC Debug/Release workflow failed (specific failing test not established); Linux GCC/Clang and Node workflows passed. Do not hide the inherited Windows failure. The third branch CI was queued; earlier runs were cancelled by concurrency. Added renderer_contract_selftest exercising paired synthetic benchmark execution and rejecting fallback, missing strict mode, mismatched hardware/checksums/RGBA, missing shared ticks/captures, invalid timings and recurring transfers. Synthetic traces are explicitly labelled and rejected by public comparison/benchmark commands; internal self-test results are synthetic-pass, never hardware pass. Final traces must declare synthetic=false and list capture_points in conditions for parity. Sampled tick sequence must exactly match first_tick/last_tick/cadence. This assumes one sample per selected simulation tick; high-refresh measurements require a future separate presentation stream. No production changes or golden edits.

    python tests/renderer_contract_test.py

The infrastructure is ready for adapter integration, not a claim of completed section 11 acceptance. Remaining gates are real adapter wiring, complete visual scenarios, mixed GPU multiplayer and real platform/performance execution.
