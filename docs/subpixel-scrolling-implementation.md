# Implementation checklist

Companion to [design](subpixel-scrolling-plan.md). Production requires independently sampled parallax layers and original palette effects. A global framebuffer offset is not the final feature.

1. Implement pure coordinate and indexed color operation primitives; add tests independent of game dependencies.
2. Expose per-plane residuals from the prepared visual camera; preserve legacy rendering when disabled.
3. Capture ordered draws, including source-remapping tools, destination-remapping tools, both transparency table orientations, shape-copy, rectangles, font and direct writes. Restrict capture to the display screen, not collision/temporary screens. Preserve legacy zero-count blitter behavior in reference tests; do not introduce unsafe out-of-bounds access in new code.
4. Implement GPU indexed composition at a finer sample grid, with explicit coverage, original draw ordering, safe read/write targets and RGB reconstruction. Validate using synthetic scenes before enabling in missions.
5. Integrate world layers, independently moving objects, special backdrop/fog/clouds, fixed UI and anchored markers; implement guard pixels and reset state.
6. Add opt-in configuration, backend fallback and documentation; run deterministic demo/golden/network tests and GL/WebGL visual/performance checks. Do not change default before all acceptance criteria are satisfied.

Verified low-level operations in 1sp_asm.cpp: Op_tool maps source; Op_shtool maps destination; Op_tr70 uses tsp[source*256+destination]; Op_tr30 reverses the axes; Op_shcopy reads another screen. A generic alpha blend is not equivalent.

Status: implementation starting. Full game build and GPU validation require repository checkout and dependencies. Do not mark integration or runtime testing complete based solely on unit tests.
