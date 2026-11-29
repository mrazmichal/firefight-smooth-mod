# GPU Conversion 6 — R6 terrain checkpoint

Base: ac07d8bae4856c70eae36f74dd807ac45a1551e8. Experimental terrain-only diagnostic, not a complete GPU gameplay backend.

## Inventory
- Level::look_at (1sp_lev.cpp): region-based ordered object gathering; plane multipliers; no dense terrain bitmap. World::display gathers planes 1–8, draws normal/soft/hard/shadow objects, then interleaves View::run. Builders run separately at simulation camera.
- Background (neutral.cpp): randomized phase grid allocated once, wrapping in run, four repeated look_at calls, widescreen margin and Smooth fine shift. Snow can recolor these tiles and plane 2. No new random calls or data format.
- Sprite::load (1sp_lmai.cpp), Lsprite::keep_prepared (1sp_ldsa.cpp): bounded packed RLE definitions, phase offsets and optional prebuilt horizontal mirror. Vertical mirror handled by CPU walker. Sprite::convert mutates definitions; free releases shared storage on final owner.
- Screen::put/shape/check (1sp_scr1.cpp): resolved pixel coordinates and RLE mode; collision check remains CPU. Screen::init can alias parent storage; copy uses row memcpy or forward transparent writes. No terrain bitmap scrolling found in this traversal; redraw visible cached phases rather than shift composite.
- Smooth prepares fixed-point camera and rounded per-plane origins. Background/fog/clouds have separate transforms. Simulation and collision buffers unchanged.

## Implemented checkpoint
Run desktop game with gl=1 gpu_terrain=1 for terrain-only GPU preview at legacy framebuffer size; gpu_terrain=2 smooth=1 for a drawable-sized terrain preview and unrounded plane residual. CPU gameplay still draws every frame and is the fallback. The preview intentionally omits View::run planes 1–9 and HUD; plane 0 sprite/clear operations are captured. Background uses existing wrap and integer fine shift; fractional background correction remains outstanding. No GPU copies of shared CPU surfaces. No assets modified.

The adapter consumes existing resolved draws, decodes bounded visual RLE on cache miss, preserves coverage/index zero and prebuilt mirror selection, reverses rows for vertical mirror, and submits original effect mode/LUT to indexed scene. 64 MiB decoded texture budget, no eviction; failure suppresses preview. Asset mutation/free and video shutdown invalidate cache. Cache uses allocation identity with explicit invalidation (not canonical stable asset IDs). Texture bytes and draw totals logged on first and every 120th presented preview frame. Actual measurements not collected. CPU full framebuffer upload remains; effect prototype snapshots whole scene and uploads LUT per effect. No dirty-strip optimization: ordered parallax layers and destination-dependent effects are not safely scrollable as one image.

## Verification / integration
Not built or run in this environment; no GPU pixel parity, replay sync, actual level screenshot, performance or hardware claims. Use a normal build from CLAUDE.md, run existing golden title and demo tests, then run a timed level1 demo with gl=1 gpu_terrain=1 and compare isolated terrain against CPU (not full frame). Exercise moving and stationary cameras, widescreen=1200, smooth=0/1/2, scale=1–4, map edges and wrap. Mode 2 needs native-resolution seam and parallax tests. Check logs for tile upload plateau after warmup. Existing CI workflow has a malformed strict GL step at base; investigate separately.

Replace temporary scope/Screen hooks with canonical visual commands when R2/R3/R5 land. Preserve background and level painter order interleaved with dynamic objects. Add GPU alias-safe copies with explicit root/view ownership; retain legacy forward transparent semantics where required. Complete background fractional projection, snow/fog/cloud paths, strict indexed readback comparison and test matrix before claiming R6 acceptance.

## Follow-up: background and transfer path
Mode 2 now unrounds background and snow background positions using the original camera-relative delta and margin clamp. Successful diagnostic presentation skips the legacy full-frame upload; the CPU frame still exists for fallback and screenshots. Dependent GPU effects copy only conservative clipped quad bounds into scratch (LUT upload remains per draw). Added same-scene opaque copy with clipped coordinates and scratch snapshot, not wired to CPU Screen::copy aliases. Added gpu_terrain_math and overlap readback fixture to gpu_gl. No execution or timing results claimed yet. Earlier descriptions of recurring CPU upload and fractional background are superseded by this follow-up.
