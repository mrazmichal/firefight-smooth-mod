#pragma once
#include <cstddef>
#include <cstdint>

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
// Abandon obsolete GL names without destroying the SDL wrapper or entry points.
// Caller must not draw until reconstruction and a complete redraw succeed.
void vd_gl_abandon_generation();
bool vd_gl_context_lost();
// Caller must first retire all bound scene owners; rebuild after restoration only.
// Supply the authoritative 256-entry palette; success does not imply a redrawn scene.
bool vd_gl_restore_presentation(const unsigned *argb);
const char *vd_gl_info (void);                // the GL version and renderer, for the log
void vd_gl_drawable_size (SDL_Window *window, int *w, int *h);
int  vd_gl_texture (int w, int h);            // the framebuffer texture (again after a mode change)
void vd_gl_free_texture (void);
// The framebuffer and its palette (0xAARRGGBB; uploaded only when it changes).
void vd_gl_upload (const unsigned char *buf, const unsigned *argb);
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
int vd_gl_scene_resize(int w, int h);
void vd_gl_scene_free();
// Changes whenever the indexed scene is destroyed (including context teardown).
std::uint64_t vd_gl_scene_generation();
// Query before acquiring a pass; a rejected acquisition must not touch its owner.
bool vd_gl_scene_active();
// Cumulative attempted full-frame transfers, in logical indexed pixels.
// Asset/LUT uploads and GPU-to-GPU snapshots are not included.
struct VdGlFrameTransfers {
  std::uint64_t legacy_uploads=0, scene_seeds=0, scene_readbacks=0;
  std::uint64_t uploaded_pixels=0, readback_pixels=0;
};
VdGlFrameTransfers vd_gl_frame_transfers();
int vd_gl_scene_begin(unsigned color);
int vd_gl_scene_seed(const unsigned char* pixels, int w, int h);
int vd_gl_scene_begin_seeded();
int vd_gl_scene_sprite(unsigned texture, float x, float y, float w, float h);
void vd_gl_scene_end();
// Diagnostic readback after end: tightly packed top-left palette indices.
// Returns 0 on invalid size/state or GL failure; output undefined on failure.
int vd_gl_scene_read_indices(unsigned char* out, int w, int h);
const char* vd_gl_scene_error();
int vd_gl_scene_present(int out_w, int out_h, int x, int y, int w, int h);

// Legacy modes 1 shape, 2 tool[src], 3 tool[dst], 5 tr70, 6 tr30.
// LUT size is 0, 256 or 65536 respectively. Dependent modes snapshot the scene.
int vd_gl_scene_effect(unsigned texture, float x, float y, float w, float h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size);

// Temporary single-scene R4 adapter: coordinates are resolved picture pixels.
// Return 0 for unsupported operations; callers must retain CPU authority.
int vd_gl_scene_effect_clipped(unsigned texture,float x,float y,float w,float h,
                       int mode,unsigned color,const unsigned char* lut,unsigned lut_size,
                       int cx,int cy,int cw,int ch);
int vd_gl_scene_clear(unsigned color);
int vd_gl_scene_rectangle(int x,int y,int w,int h,unsigned color,const unsigned char* tool);
int vd_gl_scene_sampled_effect(int x,int y,int w,int h,int sx,int sy,const unsigned char* lut);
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

int vd_gl_scene_native_shcopy(const unsigned char* data,std::size_t size,
    int width,int height,double x,double y,double w,double h,bool mirror,
    int clip_x,int clip_y,int clip_w,int clip_h,int source_dx,int source_dy);

// Copy from an independent top-left indexed sprite texture (R channel;
// coverage is ignored). Caller guarantees declared dimensions and lifetime.
int vd_gl_scene_copy_scaled(unsigned source,float x,float y,float w,float h,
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

// Experimental immediate opaque atlas draw. No CPU fallback; returns 0 on
// allocation/upload failure. Asset IDs/revisions share invalidation with the
// standalone cache. Atlas pages persist across scene resize, not context loss.
int vd_gl_scene_atlas_sprite(std::uint64_t id,std::uint64_t revision,
    const unsigned char* bytes,std::size_t size,int sw,int sh,
    float x,float y,float w,float h);

// Immediate atlas sprite effects (0/1/2/3/5/6); same clipping and ordering
// as standalone effects. Copy modes require separate backing coordinates.
int vd_gl_scene_atlas_effect_clipped(std::uint64_t id,std::uint64_t revision,
    const unsigned char* bytes,std::size_t size,int sw,int sh,
    float x,float y,float w,float h,int mode,unsigned color,
    const unsigned char* lut,unsigned lut_size,int cx,int cy,int cw,int ch);

// Borrowed CPU definitions remain alive throughout this synchronous call.
struct VdGlAtlasInstance {
  std::uint64_t id,revision;
  const unsigned char* bytes;
  std::size_t size;
  int sw,sh;
  float x,y,w,h;
};
int vd_gl_scene_atlas_batch(const VdGlAtlasInstance* instances,int count,
                           int cx,int cy,int cw,int ch);
std::uint64_t vd_gl_atlas_batch_draws();

// Cumulative attempted GL submissions and logical bytes, not GPU timings or
// driver memory. Atlas residency is a current gauge, other fields monotonic.
struct VdGlPerformance {
  std::uint64_t scene_draws=0, present_draws=0, batch_draws=0, batch_instances=0;
  std::uint64_t atlas_hits=0, atlas_misses=0, atlas_uploads=0, atlas_bytes=0;
  std::uint64_t sprite_uploads=0, sprite_bytes=0, scratch_copies=0, scratch_bytes=0;
  std::uint64_t atlas_resident=0, atlas_peak=0;
};
VdGlPerformance vd_gl_performance();
