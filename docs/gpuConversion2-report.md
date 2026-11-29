# GPU Conversion 2 — R2 checkpoint

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8. This is an integrated but unverified implementation checkpoint, not the R2 exit gate.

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

Queue::submit copies command values, including definition and LUT bytes, and retains surface handles. FIFO execution is the sequence; no sorting. On flush failure, remaining batch is discarded and the caller must recover at a safe boundary. Backend::execute is the dispatch seam for sprite, rectangle, clear, copy, effect and present; unsupported operations must reject. Coordinates::fractional16 reserves signed fixed-point positions; parity uses resolved integer rectangles. Actual fractional rasterization belongs to R5. CPU adapter implements clear, solid/LUT rectangle, snapshot and legacy-row copy, and delegates visual sprite modes 0/1/2/3/5/6 to original walkers in 1sp_render.cpp. Mode 4 and collision stay immediate. Legacy opaque copies now use memmove per row (previous overlapping memcpy was undefined); keyed copies retain forward pixel order. No GPU backend is selected.

## Integration requirements and conflicts

R3: use the captured RLE definition and key (asset, revision, phase, artworkType, definitionMirror). IDs are allocated on Sprite::Data creation and shared by clones; Sprite::convert increments the shared revision. Captured bytes remain independent of reload/free. Keep mode 7 outside queue and preserve original walkers. Verify other mutation paths and avoid repeated capture overhead by revision-aware immutable resources.
R4: audit legacy copy order, implement remaining modes and clipping; do not silently substitute snapshot behavior for existing overlapping copies.
R5: supply pre-rounding visual coordinates without applying Screen scale/fine origin twice.
R6/R7: migrate complete visual passes, font, terrain, FLC, capture and driver lifetime; Screen::adr is removed, but driver screen_buf remains CPU-owned, so no GPU ownership should be enabled there yet.
R8/R9: connect actual transfers, GL resource lifetime, dirty tracking and recovery; do not introduce GPU dependencies in CPU/headless paths.
Expected conflicts: 1sp_scr1.cpp, 1sp.h, 1sp_scr2.cpp, 1sp_vdrv.cpp, source/CMakeLists.txt and any competing command types. Prefer shared contract over competing surface IDs; reconcile semantics before merging. No defaults changed.

## Verification

Added render_surface CTest covering nested offsets, stride padding, copied command parameters, ordered overlapping snapshot copy, retained old allocation, GPU authority rejection and generation invalidation. Not executed in this environment. Full game build, golden hashes and deterministic demos are unverified; no golden files changed. Run the existing platform workflow presets and render_surface before treating this as canonical. The GitHub connector was used instead of local git because github.com could not resolve; commits are already remote. No merge performed.

Outstanding acceptance blockers: exhaustive inventory and real game tests; verify view/reinit layout restrictions, performance of per-command RLE/LUT copies, CPU presentation and mode 4 integration, explicit backend transfers, and golden/demo parity.

## Integrated ownership and access audit update

- 1sp_scr1.cpp: Screen::init wraps external bytes; repeated framebuffer init reuses the root if pointer/layout match. Screen copy shares the handle, nested view offsets are root-relative. CPU access uses cpu_read/cpu_write. Mixed-stride views and incompatible root reinit fail explicitly. Parent pointer is still used by explicit reinit and must outlive that operation; ordinary drawing uses only retained storage. External owner must call invalidate_storage before free. Independently wrapping the same raw allocation is not an alias registry.
- 1sp_vdrv.cpp: 259/275/337 owner alloc/free/rebind; last_screen invalidated before free. Direct driver border clears, uploads and screenshots still use the CPU-owned screen_buf; future GPU selection must replace these at the pass boundary.
- game/gobj.cpp: 1133–1153 LowColis allocates and frees CPU collision buffers; invalidate before free. Cmanager (1sp_scr2.cpp:42–110) reads/writes CPU indices and maps them to gameplay object IDs; never GPU migrate.
- game/neutral.cpp:914–919 darkness side strips are short-lived nested views of main screen. game/game.cpp:1225,1278 and world.cpp:610,1174 copy Screen by value; shared storage preserves backing. game/view.cpp:119–128 Display obtains/releases/presents driver screen.
- 1sp_ldsa.cpp:16–47 keep_prepared creates contiguous definition blocks and mirrors; 1sp_lmai.cpp:261–290 creates shared Data and transfers block pointers/lengths; 1sp_main.cpp:57–133 conversion, shallow clones and final owner free. Commands capture exact row bytes through terminator within allocation bounds. This is not a full validation of malformed runs; trusted engine-generated definitions only.
- 1sp_lreb.cpp:19–21,228–322 src.adr is a sprite-builder scratch buffer, not Screen; retain CPU ownership. FLC and font access remain immediate CPU; no new regular transfer.

### Latest verification checkpoint

CI for 7916d82 was pending when checked; 072eab9 was in progress. No successful game build or regression gate observed. Earlier runs cancelled. Test additions cover borrowed alias invalidation, queued stale view rejection, captured LUT, and legacy keyed overlapping row order. No golden files modified. No other branch changed. The canonical interface is a candidate until reviewed and tested. GPU visual storage is not enabled in gameplay.
