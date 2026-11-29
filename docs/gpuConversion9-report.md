# GPU Conversion 9 — performance optimization

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8 (feature/gpu-renderer).
This is a partial R9 implementation, not an acceptance sign-off. No gameplay defaults or other branches are changed.

## Implementation

- 1sp_gpu_atlas.h: GL-independent RG8UI shelf allocation, configurable page dimensions and byte budget, texture limit supplied by caller, generation invalidation on whole-page recycling, explicit pin/release. Oversize or exhausted pinned pages return failure. Page allocation accounting excludes CPU metadata and driver overhead. Handles are allocator/context-local and must not be fabricated or reused across allocator lifetimes.
- 1sp_gpu_batch.h: linear contiguous grouping by complete immutable state identity. Dependent effects are singleton barriers. No sorting. Counters are reusable.
- 1sp_gl.cpp: conservative clipped destination copies with top-left to GL coordinate conversion; scratch remains full size, so fragment lookup is unchanged. LUT caching compares bytes, not pointer identity; same-size changes use subimage uploads. Cache is invalidated on scene teardown. Counters expose attempted LUT transfers, scene draws and copy bytes. Resident bytes are an estimate, not driver allocation. Readback and peak counters are placeholders; legacy uploads and sprite allocations are not included.
- tests/gpu_optimization_test.cpp: standalone CPU allocator and batch test with timed synthetic planner workload.

## Reproduction and measurements

Compile the standalone test from repository root:
```sh
c++ -std=c++17 -O2 -Wall -Wextra tests/gpu_optimization_test.cpp -o /tmp/gpu_optimization_test
/tmp/gpu_optimization_test
```

No compilation, test execution, GPU timings or hardware measurements were performed during this connector-only implementation. No speedup is claimed. The synthetic test is not yet registered with CTest. The expected planner workload is 10 million commands and 200,000 batches; these are fixture expectations, not measured results.

For actual GPU comparison, run the strict gpu_gl test on desktop and WebGL contexts. Compare raw indexed readbacks between baseline and optimized paths, including overlapping dependent effects, negative and fractional coordinates, all edges, index zero with coverage, LUT mutation and alternating tables. Existing final RGB comparisons do not establish raw indexed parity. Use identical workload, dimensions, warmup and configuration; collect at least three runs, median and p95/p99 CPU and GPU timings separately. Record hardware, driver, vsync, uploads, readbacks, copies, memory and draw submissions. Include 640x400 through supported higher resolutions and effect-heavy workloads. Do not use glFinish in the gameplay path. 8K and 240 Hz are stretch targets.

## Integration requirements and remaining work

Atlas is allocation metadata only; implement actual RG8UI page textures, bounded subimage uploads, stable asset/revision mapping, GL_MAX_TEXTURE_SIZE query and standalone/fallback policy. Pin before queueing; release after ordered GL submission (or fence for asynchronous reuse outside the owning command stream). Invalidate all handles on context loss. Account for actual texture allocation and all cache budgets. Whole-page recycling is intentionally simple, not LRU.

Batch planner is not wired to GL submission. Investigate glDrawArraysInstanced with per-instance origin, extent and atlas rect; use integer texelFetch within the rect and preserve ordered primitives. Validate overlapping draws on desktop and WebGL. Include all view, clip, target, shader, LUT and generation state in keys. Never group dependent effects without proving independence.

Add explicit LUT revision identities (current implementation uses exact byte comparison), multiple cached LUTs if measurements justify it, cached uniform locations and GL state transitions. Add raw index readback instrumentation, accurate peak/allocation accounting, optimized/unoptimized switch and parity fixtures. Consider a smaller scratch texture with coordinate offsets after measuring memory/copy cost. Validate clipping around floating-point raster boundaries; current prototype copies conservative floor/ceil bounds.

Full gameplay integration, actual atlas draw batching, CTest registration, exact indexed parity and hardware benchmark acceptance remain outstanding. No merge is authorized by this work.
