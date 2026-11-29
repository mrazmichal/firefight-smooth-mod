# GPU Conversion 2 — R2 checkpoint

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8. This is a partial implementation, not the R2 exit gate.

## Inventory (base line numbers)

| File | Access | Ownership / migration |
|---|---|---|
| 1sp_scr1.cpp: 83–96 | global RLE destination and walker | immediate borrowed Screen memory; mode 7 remains CPU authoritative; capture resolved parameters before dispatch |
| 1sp_scr1.cpp: 151–217 | plot/plotnc, check/checknc | direct rows; reads can be simulation-visible; preserve conversion and upside-down rules |
| 1sp_scr1.cpp: 245–286 | solid and tool rectangles | ordered writes; tool uses mutable LUT |
| 1sp_scr1.cpp: 305–344 | opaque and keyed copies | source and destination can alias; legacy row order and memcpy overlap need investigation |
| 1sp_scr1.cpp: 350–360 | clear | only visible width, not padding; resets text cursor |
| 1sp_scr1.cpp: xinit/init/reinit | raw backing pointers, parent Screen pointer | external owner, nested aliases; parent reinit currently recalculates view on explicit reinit |
| 1sp_scr2.cpp: 166,174 | glyph rows | visual writes, migrate with font path |
| 1sp_scr2.cpp: 312,322 | capture | CPU reads; explicit readback for GPU |
| 1sp_font.cpp: 578 | scaled glyph writes | borrowed row pointer |
| 1sp_vdrv.cpp: 259,275–278,337 | screen_buf allocate/free/last_screen init | driver owns allocation, Screen borrows it; invalidate views before free |
| 1sp_vdrv.cpp: 345–346,386,406–412,514–528,563–564 | border clear, upload, CPU conversion, screenshots, clear | visual writes and presentation reads; preserve scale check and palette |
| 1sp_flic.cpp: 351,357 | frame_buffer clear/copy | decoder-owned dynamic source; explicit upload at transition |
| 1sp_vide.cpp: 162,175 | palette/tsp mutation | resource version or snapshot before enqueue |
| game/world.cpp: 263–288 | level/parameter memcpy | authoritative simulation; do not migrate |
| game/world.cpp: 617,1208,1619,2630,2726,2748; game/view.cpp:124 | Display::copy2vga | presentation boundary; trace source and destination |

This is a targeted inventory, not a complete repository-wide audit. Remaining: all external Screen allocations, terrain and HUD aliases, sprite definition allocation/free/reload and _pconv, collision manager, display_service, FLC direct row writes, and transitive raw pointer users. A full source checkout was blocked by DNS in the execution environment.

## Public contract

Namespace ff_render, header 1sp_render.h. SurfaceStorage owns indexed CPU bytes for cpu/synchronized roles; visual has no CPU bytes. Root identity is the shared storage object, not a Screen address. Backend resources must retain that identity and generation until execution completes. Nested SurfaceView coordinates are root-relative; subview offsets are local to parent; stride belongs to root. Replacing a root handle leaves existing views alive on old allocation. invalidateGpu increments generation; old views and queued commands must be rejected, recreate views explicitly. CPU-only storage cannot be marked GPU-written. Authority is whole-root (conservative, no dirty-region optimization). uploaded/readback are completion notifications, not transfer implementations. GPU-only content lost on invalidation becomes invalid; no fabricated fallback. CPU pointers are immediate borrows, never cached across command/authority boundaries. No thread safety.

Queue::submit copies command values, including definition and LUT bytes, and retains surface handles. FIFO execution is the sequence; no sorting. On flush failure, remaining batch is discarded and the caller must recover at a safe boundary. Backend::execute is the dispatch seam for sprite, rectangle, clear, copy, effect and present; unsupported operations must reject. Coordinates::fractional16 reserves signed fixed-point positions; parity uses resolved integer rectangles. Actual fractional rasterization belongs to R5. CPU adapter currently implements clear, rectangle and snapshot copy only. Copy snapshot is a new API contract, not a claim of legacy overlap equivalence; keep legacy copy path until audited. Legacy clear and solid rectangle share fillRows with the reference adapter. Other legacy paths are unchanged.

## Integration requirements and conflicts

R3: establish immutable bounded sprite definition and stable asset identity/revision; migrate Screen sprite calls only after ownership is explicit. Keep mode 7 outside queue and preserve original walkers.
R4: audit legacy copy order, implement remaining modes and clipping; do not silently substitute snapshot behavior for existing overlapping copies.
R5: supply pre-rounding visual coordinates without applying Screen scale/fine origin twice.
R6/R7: migrate complete visual passes, font, terrain, FLC, capture and driver lifetime; raw adr and screen_buf remain accessible on legacy Screen, so no GPU ownership should be enabled there yet.
R8/R9: connect actual transfers, GL resource lifetime, dirty tracking and recovery; do not introduce GPU dependencies in CPU/headless paths.
Expected conflicts: 1sp_scr1.cpp, 1sp.h, 1sp_scr2.cpp, 1sp_vdrv.cpp, source/CMakeLists.txt and any competing command types. Prefer shared contract over competing surface IDs; reconcile semantics before merging. No defaults changed.

## Verification

Added render_surface CTest covering nested offsets, stride padding, copied command parameters, ordered overlapping snapshot copy, retained old allocation, GPU authority rejection and generation invalidation. Not executed in this environment. Full game build, golden hashes and deterministic demos are unverified; no golden files changed. Run the existing platform workflow presets and render_surface before treating this as canonical. The GitHub connector was used instead of local git because github.com could not resolve; commits are already remote. No merge performed.

Outstanding acceptance blockers: complete inventory; actual Screen storage integration and stale-pointer prevention on legacy paths; CPU sprite/effect/present delegation; explicit backend transfer implementation; test execution and golden/demo parity.
