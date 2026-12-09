#pragma once
#include <cstddef>
#include <cstdint>
#include "1sp_lut.h"

// Mods: gl. The picture through OpenGL: the 8-bit framebuffer goes up as a one-channel texture
// and the palette as a 256x1 one; a fragment shader looks the colours up and scales the picture
// into the window (nearest, or the "sharp bilinear" of [Mods] fill). OpenGL ES 3.0 (WebGL 2) in
// the browser, OpenGL 3.3 core on the desktop. This file includes only SDL: SDL_opengl.h brings in
// the real <windows.h>, which the engine headers stand in for.

struct SDL_Window;

void vd_gl_attributes (void);                 // before the window is made with SDL_WINDOW_OPENGL
// The context and the shaders; on failure 0 (nothing is left) and the reason in *error.
int  vd_gl_init (SDL_Window *window, const char **error);
void vd_gl_quit (void);                       // the context and everything in it
// Lost context: abandon all GL names, invalidate scene generation and dispose
// of the SDL context wrapper. Caller must rebuild at a safe frame boundary.
void vd_gl_quit_lost();
bool vd_gl_context_lost();
// Caller must first retire all bound scene owners; rebuild after restoration only.
bool vd_gl_restore_presentation();
const char *vd_gl_info (void);                // the GL version and renderer, for the log
void vd_gl_drawable_size (SDL_Window *window, int *w, int *h);
int  vd_gl_texture (int w, int h);            // the framebuffer texture (again after a mode change)
void vd_gl_free_texture (void);
// The framebuffer and its palette (0xAARRGGBB; uploaded only when it changes).
void vd_gl_upload (const unsigned char *buf, const unsigned *argb);
bool vd_gl_cpu_submission_ok();
// The picture into dst (window pixels, from the top left) of an out_w x out_h drawable, black
// around it. sharp>=2: scaled up by whole pixels to sharp times the framebuffer, then bilinear to
// dst; otherwise nearest.
void vd_gl_draw (int out_w, int out_h, int dst_x, int dst_y, int dst_w, int dst_h, int sharp);
void vd_gl_swap (SDL_Window *window);

// Experimental sprite primitives. Handles belong to the current GL context; free
// before context destruction. Draw after palette upload, in the active viewport.
// This draws opaque indexed texels to RGB output; dependent LUT effects and the
// indexed scene framebuffer are not implemented by this prototype.
unsigned vd_gl_sprite_create(int w, int h, const unsigned char *index_coverage);
void vd_gl_sprite_free(unsigned texture);
int vd_gl_sprite_draw(unsigned texture, float x, float y, float w, float h,
                      int view_w, int view_h);

// Experimental indexed scene target. Only opaque sprites so far. Render at
// drawable resolution, end the pass, then resolve the palette to the window.
// All calls use the owning GL context; do not interleave legacy draws in a pass.
void vd_gl_palette(const unsigned *argb);
bool vd_gl_rgb_requested();
bool vd_gl_rgb_enabled();
// Diagnostic A/B switch; affects subsequent RGB submissions only.
void vd_gl_set_rgb_sparse(bool enabled);
void vd_gl_rgb_palette(const unsigned* variants,int active);
void vd_gl_rgb_gamma(const char* curve);
int vd_gl_rgb_capture(unsigned* argb,int w,int h);
int vd_gl_scene_resize(int w, int h);
void vd_gl_scene_free();
// Changes whenever the indexed scene is destroyed (including context teardown).
std::uint64_t vd_gl_scene_generation();
// Query before acquiring a pass; a rejected acquisition must not touch its owner.
bool vd_gl_scene_active();
// Cumulative attempted full-frame transfers, in logical indexed pixels.
// Asset/LUT uploads and GPU-to-GPU snapshots are not included.
struct VdGlFrameTransfers {
  std::uint64_t legacy_uploads=0, scene_readbacks=0;
  std::uint64_t uploaded_pixels=0, readback_pixels=0;
};
VdGlFrameTransfers vd_gl_frame_transfers();
int vd_gl_scene_begin(unsigned color);
int vd_gl_scene_begin_seeded();
int vd_gl_scene_sprite(unsigned texture, double x, double y, double w, double h);
void vd_gl_scene_end();
// Diagnostic readback after end: tightly packed top-left palette indices.
// Returns 0 on invalid size/state or GL failure; output undefined on failure.
int vd_gl_scene_read_indices(unsigned char* out, int w, int h);
const char* vd_gl_scene_error();
int vd_gl_scene_present(int out_w, int out_h, int x, int y, int w, int h);

// Default 16x16 indexed compositor; disable with ?tiled=0 (web) or FF_TILED=0.
// A false return from tile_sprite means the caller must use the immediate path.
void vd_gl_set_tiled(bool enabled);
// Opt-in web gameplay diagnostics. CPU milliseconds are submission time, not GPU time.
bool vd_gl_profile_enabled();
void vd_gl_profile_begin();
void vd_gl_profile_render(double sim_ms);
void vd_gl_profile_display(double prepare_ms,double display_ms);
void vd_gl_profile_finish();
// Coarse, optional CPU scopes; nested scopes (e.g. palette/acquire) are inclusive.
enum class VdGlCpuPhase { acquire, palette, gather, terrain, objects, hud, rgbFlush, rgbPresent, count };
double vd_gl_profile_cpu_begin();
void vd_gl_profile_cpu_end(VdGlCpuPhase phase,double start);
void vd_gl_profile_rle_size(bool hit,size_t bytes);
bool vd_gl_profile_detail_active();
void vd_gl_profile_object(const char* type,int priority,bool shadow,double transform_ms,double draw_ms);
void vd_gl_profile_asset_name(uint64_t id,const char* name,int phase,int mirror);
struct VdGlCpuScope {
  VdGlCpuPhase phase;
  double start;
  explicit VdGlCpuScope(VdGlCpuPhase p):phase(p),start(vd_gl_profile_cpu_begin()) {}
  ~VdGlCpuScope(){ if(start>=0) vd_gl_profile_cpu_end(phase,start); }
  VdGlCpuScope(const VdGlCpuScope&)=delete;
  VdGlCpuScope& operator=(const VdGlCpuScope&)=delete;
};
bool vd_gl_tiled_enabled();
void vd_gl_scene_flush_tiles();
// Only at the start of a complete gameplay redraw, after screen acquisition.
// A no-op on the immediate/CPU path; no GL clear or draw on the tiled path.
void vd_gl_scene_begin_full_frame();
struct VdGlAtlasSource {
  std::uint64_t id,revision;
  const unsigned char* bytes;
  std::size_t size;
  int w,h;
};
// Called synchronously after mission loading or context restoration.
bool vd_gl_atlas_available();
void vd_gl_prepare_atlas(const VdGlAtlasSource* sources,std::size_t count);
int vd_gl_tile_sprite(std::uint64_t id,std::uint64_t revision,const unsigned char* bytes,std::size_t size,
                       int aw,int ah,double x,double y,double w,double h,int mode,unsigned color,
                       int cx,int cy,int cw,int ch,const ff_render::LutHandle& lut,const ff_render::RgbEffect& rgb={});

// Anonymous LUTs are interned only for tiled submission; reference calls keep their original bytes.
ff_render::LutHandle vd_gl_tile_anonymous_lut(const unsigned char* bytes,std::size_t size);

// Raw packed index/coverage (glyph or independent copy) and solid rectangles.
int vd_gl_tile_pixels(const unsigned char* bytes,std::size_t size,int aw,int ah,
                      double x,double y,double w,double h,int mode,int value,
                      int cx,int cy,int cw,int ch);
int vd_gl_tile_rectangle(int x,int y,int w,int h,unsigned color,const ff_render::LutHandle& lut,const ff_render::RgbEffect& rgb={});

// Scene copy with exact prefix or legacy row order. Unsupported overlap falls back.
int vd_gl_tile_copy(int sx,int sy,int x,int y,int w,int h,int transparent,bool snapshot);

// Queue a sampled LUT rectangle with an exact source-pixel prefix replay.
// Return 0 if the immediate reference path is required.
int vd_gl_tile_sampled_effect(int x,int y,int w,int h,int sx,int sy,
                              const ff_render::LutHandle& lut,const ff_render::RgbEffect& rgb={});

// Legacy modes 1 shape, 2 tool[src], 3 tool[dst], 5 tr70, 6 tr30.
// LUT size is 0, 256 or 65536 respectively. Dependent modes snapshot the scene.
int vd_gl_scene_effect(unsigned texture, double x, double y, double w, double h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size,
                       const ff_render::LutHandle& resource={});

// Temporary single-scene R4 adapter: coordinates are resolved picture pixels.
// Return 0 for unsupported operations; callers must keep the CPU path.
int vd_gl_scene_effect_clipped(unsigned texture,double x,double y,double w,double h,
                       int mode,unsigned color,const unsigned char* lut,unsigned lut_size,
                       int cx,int cy,int cw,int ch,const ff_render::LutHandle& resource={});
int vd_gl_scene_clear(unsigned color);
int vd_gl_scene_rectangle(int x,int y,int w,int h,unsigned color,const unsigned char* tool,
                          const ff_render::LutHandle& resource={});
int vd_gl_scene_sampled_effect(int x,int y,int w,int h,int sx,int sy,const unsigned char* lut,
                               const ff_render::LutHandle& resource={});
int vd_gl_scene_plot(int x,int y,int block,unsigned color,bool checked);
int vd_gl_scene_shcopy(unsigned mask,int x,int y,int w,int h,int sx,int sy);
int vd_gl_scene_copy_snapshot(int sx,int sy,int x,int y,int w,int h,int transparent=-1);
int vd_gl_scene_copy(int sx,int sy,int x,int y,int w,int h,int transparent=-1);

// Diagnostic only: read active scene indices in top-left row-major order.
int vd_gl_scene_read_indices(unsigned char* output,std::size_t size);
// Ordered legacy shcopy for tightly packed root storage. The signed byte
// offset is source base minus destination base, not a texture-coordinate delta.
// RLE is bounded, coordinates and clip are resolved root picture pixels.
int vd_gl_scene_shcopy_rle(const unsigned char* data,std::size_t size,
                          int width,int height,int x,int y,int k,bool mirror,
                          int clip_x,int clip_y,int clip_w,int clip_h,std::int64_t offset);

int vd_gl_scene_shcopy_spans(const unsigned char* data,std::size_t size,
    int width,int height,double x,double y,double w,double h,bool mirror,
    int clip_x,int clip_y,int clip_w,int clip_h,int source_dx,int source_dy);

// Copy from an independent top-left indexed sprite texture (R channel;
// coverage is ignored). Caller guarantees declared dimensions and lifetime.
int vd_gl_scene_copy_scaled(unsigned source,double x,double y,double w,double h,
                            int cx,int cy,int cw,int ch,int transparent);
int vd_gl_scene_copy_texture(unsigned source,int source_w,int source_h,
                             int sx,int sy,int x,int y,int w,int h,int transparent=-1);

// Scene-local bounded cache of compiled glyph masks, independent of ink/scale.
unsigned vd_gl_scene_cached_glyph(int w,int h,const unsigned char* pixels,std::size_t size);

// One scene-local cached independent source, exact packed index/coverage bytes.
// Borrowed texture remains valid until replacement or scene destruction.
unsigned vd_gl_scene_cached_copy_source(int w,int h,const unsigned char* pixels,std::size_t size);

// Canonical R2 asset IDs reserve six slots per phase (type and definition mirror).
unsigned vd_gl_asset_texture(std::uint64_t id,std::uint64_t revision,const unsigned char* bytes,
                             std::size_t size,int w,int h);
const char* vd_gl_asset_error();
void vd_gl_asset_invalidate(std::uint64_t first,std::uint64_t count);
void vd_gl_asset_abandon();

// Cumulative attempted GL submissions and logical bytes, not GPU timings or
// driver memory. Atlas residency is a current gauge, other fields monotonic.
struct VdGlPerformance {
  std::uint64_t scene_draws=0, present_draws=0;
  std::uint64_t sprite_uploads=0, sprite_bytes=0, scratch_copies=0, scratch_bytes=0;
  std::uint64_t gl_error_checks=0;
  std::uint64_t lut_requests=0, lut_cache_hits=0, lut_uploads=0, lut_uploaded_bytes=0;
  std::uint64_t lut_overflows=0, lut_resident=0;
  std::uint64_t tile_batches=0, tile_sprites=0, tile_references=0, tile_data_bytes=0;
  std::uint64_t atlas_page_evictions=0, atlas_eviction_flushes=0, atlas_late_uploads=0;
};
VdGlPerformance vd_gl_performance();
// Frame-boundary glGetError polling (one per frame). Off removes it entirely.
void vd_gl_set_checks(bool on);
