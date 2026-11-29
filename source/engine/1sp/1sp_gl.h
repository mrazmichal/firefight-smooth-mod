#pragma once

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
int vd_gl_scene_begin(unsigned color);
int vd_gl_scene_sprite(unsigned texture, float x, float y, float w, float h);
void vd_gl_scene_end();
int vd_gl_scene_present(int out_w, int out_h, int x, int y, int w, int h);

// Legacy modes 1 shape, 2 tool[src], 3 tool[dst], 5 tr70, 6 tr30.
// LUT size is 0, 256 or 65536 respectively. Dependent modes snapshot the scene.
int vd_gl_scene_effect(unsigned texture, float x, float y, float w, float h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size);

#include "1sp_gpu_batch.h"
// Counts scene draws and attempted LUT transfers/copies; resident bytes exclude driver overhead.
ff_gpu::PerformanceCounters vd_gl_scene_counters();
void vd_gl_scene_reset_counters();

// Atlas cache callbacks; destroy caches before context teardown.
int vd_gl_texture_limit();
unsigned vd_gl_atlas_create(int w,int h);
bool vd_gl_atlas_upload(unsigned texture,int x,int y,int w,int h,const unsigned char* data);
struct VdAtlasInstance { float x,y,w,h; int sx,sy,sw,sh; };
// Caller pins every handle until submission, supplies one compatible page,
// and splits at effects, clears, copies or any other state boundary.
int vd_gl_scene_atlas_batch(unsigned texture,const VdAtlasInstance* instances,std::size_t count);
// Debug-only raw bottom-up index readback; desktop GL baseline.
int vd_gl_scene_read_indices(unsigned char* out,std::size_t size);
