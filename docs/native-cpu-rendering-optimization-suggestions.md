# Native CPU Rendering Optimization Suggestions

Status: proposal, not implemented or benchmarked. Based on the integration branch review at `6809ccf54e013e8c9b3a3e11d06d470a6d94cf7e`. Recheck current code before implementation. This complements [the integration plan](cpu-gpu-integration-merge-plan.md) and [implementation checklist](../implementation_plan.md), without changing their scope or acceptance status.

## Design philosophy

Native CPU is an approved deliverable with academic and educational value, not just a fallback. Prefer a simple, readable, portable implementation with adequate performance to a substantially more complicated but faster implementation. Optimize algorithms before hardware-specific instructions. Introduce complexity only when measurements justify it. Preserve Legacy CPU and Native GPU behavior.

## Shared CPU/GPU infrastructure

Reuse existing components rather than refactoring working GPU code for hypothetical benefits. Share rules and data contracts, not necessarily rasterization algorithms.

| Component | Benefit to both backends | Risk |
| --- | --- | --- |
| RLE decoder, coverage and source runs | Single asset interpretation, less duplication | Low if reused unchanged |
| Fixed-point projection, clipping and pixel-center rules | Consistent zoom, mirror and subpixel geometry | Low if existing semantics are preserved; high if rounding changes |
| Asset identity and revision semantics | Reliable cache invalidation | Low to medium |
| Indexed 8-bit color and LUT semantics | Compact working data and palette fidelity | Low |
| Existing ff_render command contract | Shared camera, smooth rendering, prediction and command ordering | Low if unchanged |
| Fixtures, replays and benchmark tools | Comparable correctness and performance evidence | Low |

Relevant starting points: `source/engine/1sp/1sp_render.h`, `1sp_gpu_rle.h` (including `SpriteRun` and optional ordered runs), and `1sp_gpu_geometry.h`. The CPU cache should remain CPU-local; GPU textures and their lifetime remain GPU-local. Do not construct CPU spans, allocate CPU buffers or perform additional CPU decoding on the GPU path merely to share an implementation.

## Native CPU: high benefit for low complexity

| Priority | Proposal | Expected benefit | Effort | Risk |
| --- | --- | --- | --- | --- |
| 1 | Precompute exact texel boundaries or sampling maps outside inner pixel loops | High: eliminate repeated division and coordinate calculations | Low | Low-medium: rounding, clipping |
| 2 | Simple RLE span rasterization for source-only operations | High: skip transparent runs, expand low-resolution texels, fill contiguous regions | Low-medium | Medium: small sprites, downscaling, ordering |
| 3 | Bounded cache of decoded source sprites, only if profiling justifies it | High if repeated decoding dominates | Low-medium | Medium: invalidation, lifetime, memory |
| 4 | Hoist render-mode selection outside inner loops where straightforward | Moderate: fewer repeated branches | Low | Low-medium: avoid duplicating large loops |
| 5 | Use standard C++ `memset`, `memcpy` and simple compiler-vectorizable loops | Moderate: portable bulk operations | Low | Low if bounds, overlap and coverage are respected |

These are qualitative estimates, not measured speedups. Keep the 8-bit framebuffer and resolve the palette at presentation. A 1920x1080 indexed buffer occupies approximately 2.07 MB versus 8.29 MB for RGBA, excluding stride and metadata.

### Recommended core algorithm

Start with the correct donor scalar implementation. For a scaled sprite, compute the destination boundaries of source texels using the existing fractional geometry contract. Walk visible source runs, clip them, skip uncovered areas and fill contiguous destination spans. At 6x enlargement one source texel covers up to 36 destination pixels, so coordinate calculations can be amortized; the destination writes are still required. Use simple row-major loops and bulk fills where appropriate. Avoid per-sprite heap allocation where a simple reusable scratch buffer suffices.

Start with modes 0 (copy), 1 (mask fill) and 2 (source LUT). Preserve coverage separately from palette index zero. For modes 3, 5 and 6, destination-dependent LUT operations still need to read the destination. Preserve mode 4 ordered shadow semantics and original run boundaries; do not reorder, merge or bulk-copy overlapping operations unless equivalence is proven. Preserve command order and clipping. Use the existing scalar implementation for operations that cannot safely use spans. Keep a small independent scalar oracle in tests rather than maintaining two full production renderers.

### Risks and mitigations

- Small sprites, scales near 1x and downscaling may make span setup slower than direct sampling. Benchmark these cases; add a simple fast-path condition only if the evidence warrants it.
- Short spans may not benefit from library bulk calls. Favor straightforward inline loops where appropriate.
- Cache misses, animation churn and cache metadata can outweigh decode savings. Cache original-resolution assets only, bound memory and preserve revision/lifetime semantics across restart and reload.
- Exact pixel-center rules, negative coordinates, mirroring, fractional zoom and clipping must match the existing contract; use wide enough integer intermediates and test bounds.
- Memory bandwidth, presentation and palette conversion may dominate at high resolution. Measure full frame time separately from rasterization; do not infer FPS gains from fewer arithmetic operations.
- Shared changes can regress GPU and Legacy CPU. Prefer additive CPU-local work; any necessary shared change must pass all backend regression tests.

## Deliberately defer

- Hand-written AVX2, AVX-512, NEON and WASM SIMD implementations.
- Multi-threaded/tiled rasterization and synchronization complexity.
- Caching fully enlarged sprites or all subpixel/zoom variants.
- Complex adaptive dispatch, multi-level caches and speculative GPU refactors.
- Aggressive optimization of ordered shadows and destination-dependent effects.

Consider these only after profiling demonstrates a substantial unmet need. Stop optimizing once performance is adequate; educational clarity is a project goal.

## Verification using existing tests

Extend existing infrastructure instead of introducing another framework. The following mapping describes proposed coverage, not a claim that existing tests already exercise Native CPU.

| Existing test/tool | Proposed reuse or extension |
| --- | --- |
| `tests/gpu_rle_test.cpp` | Shared decode, coverage, index zero, malformed data and ordered runs |
| `tests/gpu_geometry_test.cpp` | Exact sampling boundaries, clipping, mirror, negative coordinates and fractional scales |
| `tests/render_surface_test.cpp` | Differential scalar/span tests, stride, aliasing and unchanged bytes outside the clip |
| `tests/gpu_cache_test.cpp` | Reuse revision, invalidation and lifecycle scenarios for CPU cache if added |
| `tests/renderer_visual.py` | Compare indexed and RGBA captures at identical state, viewport and interpolation phase |
| `tests/check_gpu_native.cmake` | Reuse replay/integration scenarios for Native CPU where applicable |
| `tests/frame_trace.py` | Draw, convert, present and simulation timings; median/P95/P99 and interpolation cadence |
| `tests/renderer_benchmark.py` | Repeated baseline versus optimized measurements under matched conditions |

Differential tests: execute identical commands against identical initial framebuffers with reference and optimized rasterization. Require zero pixel differences, unchanged guard/padding bytes and correct ordered effects. Include randomized reproducible cases, extreme clipping, literal/fill runs, all modes and both enlargement and downscaling. Use sanitizers where available.

Integration: reuse representative existing replays (e.g. level1, green3, gray1, net3 where applicable). Compare Native CPU reference and optimized output exactly; compare GPU output according to the shared parity contract. Preserve authoritative simulation/RNG/replay traces across all backends. Exercise restart, resize, asset reload and backend switching where supported.

Performance: benchmark Release builds, identical hardware and scenes, 720p/1080p/1440p/4K, representative zoom settings, small and large sprites, cold and warm cache. Use at least five repeated paired runs for key cases; disable VSync for throughput and enable it separately for pacing. Record median/P95/P99 draw and full-frame times, memory usage and cache statistics if relevant. Test desktop x86-64, ARM and WebAssembly where supported. Shared CI runners are suitable for correctness but noisy for hard performance gates.

Suggested experimental targets (not mandatory checklist changes): at least 20% lower median draw time in a representative 1080p workload, no meaningful P99 regression (investigate sustained >5% deterioration beyond measurement noise), no significant Legacy CPU/GPU performance regression, and exact reference parity. Retain a simpler implementation if the gain does not justify added complexity.

## Implementation order

1. Integrate or confirm the existing Native CPU reference under the shared contract; verify correctness and lifecycle.
2. Record a reproducible baseline and identify the actual bottleneck.
3. Remove redundant geometry calculations; test and measure independently.
4. Add simple spans for source-only modes; test and measure independently.
5. Add bounded decoded-sprite caching only if profiling supports it.
6. Run cross-backend regression tests and benchmarks; document results and complexity trade-offs. Keep only changes with demonstrated practical benefit.

The main hypothesis is that exact precomputed geometry plus simple RLE spans provides the best return on implementation effort. It remains a hypothesis until measured. No additional permanent backend or mandatory acceptance items are proposed.
