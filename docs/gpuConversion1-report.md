# GPU Conversion 1 — R1 report

Status: partial implementation, **not verified / R1 exit gate not met**.

Base: `ac07d8bae4856c70eae36f74dd807ac45a1551e8` (`feature/gpu-renderer`). The requested branch already existed at this exact commit. Changes published through GitHub Git data API because local Git could not resolve github.com. No merges or force pushes.

## Changes

- `source/engine/1sp/1sp_gl.h`, `.cpp`: diagnostic top-left raw index readback after ending scene; integer RGBA/unsigned-int readback to accommodate ES/WebGL read format constraints; runtime desktop/ES shader preamble selection; shader link diagnostics. Readback is test/debug only, allocates staging memory, and does not enter gameplay. Assumes renderer owns GL state and default pack alignment is four.
- `tests/gpu_gl_test.cpp`: compare raw indices independently of resolved RGB; displaced overlapping dependent effects with noncommutative LUT; fractional nonuniform scaling, negative clipping, manually vertically mirrored texture and odd-width target. Mirroring fixture is isolated, not a production mirror API test. CPU oracle is synthetic, not the legacy walker.
- `source/CMakeLists.txt`: optional native ES context test (`FF_GPU_GLES_TEST`, requires `FF_GPU_GL_TEST`). Test rejects mismatched desktop/ES context and does not fall back to CPU renderer. A GL implementation such as Mesa llvmpipe is not rejected; physical GPU verification requires recording renderer identity.

## Test results and limitations

No tests were executed. Local Git remote access failed with DNS resolution error; no full checkout/build was available. No CPU golden outputs changed. Existing gpu_rle, gpu_geometry and gpu_cache tests were not extended or executed. Desktop GL, native GLES, WebGL 2 and physical GPU behavior remain unverified. No compilation or runtime fixes are claimed as verified. No CPU benchmark measured. LUT tests are representative, not exhaustive. Fractional tie behavior, actual legacy mirror/decode integration, all-edge clipping and real assets remain to be verified. Readback format portability needs actual driver testing.

## Integration / reproduction

From a normal checkout with dependencies and VCPKG_ROOT configured per CLAUDE.md:

```sh
git fetch origin
git switch gpuConversion1
cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GLES_TEST=ON
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug -R 'gpu_(rle|geometry|cache|gl)' --output-on-failure
ctest --preset linux-gcc-debug --output-on-failure
```

Use a real SDL video driver with desktop GL and GLES support; run desktop and ES separately if only one is supported. Record GL version/renderer printed by harness and investigate every mismatch before adjusting code or fixtures. Run Release and other native presets, and Node CPU suite. WebGL browser harness is outstanding. Benchmark unchanged CPU baseline per plan section 10 at scales 1–4, same scene/settings, at least three repetitions; record median and tail timings. Do not mark R1 complete until build and runtime results are recorded.

Expected merge conflicts: GL loader/shader selection, scene interface, CMake GPU test registration, and GPU test harness if parallel agents touch these. Preserve raw readback contract, strict test selection and existing CPU defaults; reconcile shared code rather than duplicating APIs. No CPU renderer, simulation, collision, goldens or default settings were intentionally modified.
