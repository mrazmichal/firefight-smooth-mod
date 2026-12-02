// Mods: gl. See 1sp_gl.h. Every GL function comes from SDL_GL_GetProcAddress, so nothing links
// against a GL library on the desktop (Windows' opengl32.dll exports only GL 1.1 anyway).

#include "1sp_gl.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_atlas.h"
#include <memory>
#include "1sp_gpu_effects.h"
#include "1sp_gpu_geometry.h"
#include <vector>
#include <SDL.h>
#include <SDL_opengl.h>
#include <string.h>
#include <stdio.h>
#include <algorithm>
#ifdef __EMSCRIPTEN__
#include <emscripten/html5_webgl.h>
#include <emscripten.h>
#endif

#ifndef APIENTRY
#define APIENTRY
#endif

#define FF_GL_FUNCTIONS(X) \
  X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
  X(GLenum, GetError, (void)) \
  X(void, GetIntegerv, (GLenum, GLint*)) \
  X(const GLubyte*, GetString, (GLenum)) \
  X(GLuint, CreateShader, (GLenum)) \
  X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const*, const GLint*)) \
  X(void, CompileShader, (GLuint)) \
  X(void, GetShaderiv, (GLuint, GLenum, GLint*)) \
  X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
  X(void, DeleteShader, (GLuint)) \
  X(GLuint, CreateProgram, (void)) \
  X(void, AttachShader, (GLuint, GLuint)) \
  X(void, LinkProgram, (GLuint)) \
  X(void, GetProgramiv, (GLuint, GLenum, GLint*)) \
  X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
  X(void, DeleteProgram, (GLuint)) \
  X(void, UseProgram, (GLuint)) \
  X(GLint, GetUniformLocation, (GLuint, const GLchar*)) \
  X(void, Uniform1i, (GLint, GLint)) \
  X(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
  X(void, Uniform2i, (GLint, GLint, GLint)) \
  X(void, Uniform4iv, (GLint, GLsizei, const GLint*)) \
  X(void, Uniform4fv, (GLint, GLsizei, const GLfloat*)) \
  X(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei)) \
  X(void, GenTextures, (GLsizei, GLuint*)) \
  X(void, DeleteTextures, (GLsizei, const GLuint*)) \
  X(void, BindTexture, (GLenum, GLuint)) \
  X(void, ActiveTexture, (GLenum)) \
  X(void, TexParameteri, (GLenum, GLenum, GLint)) \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
  X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
  X(void, PixelStorei, (GLenum, GLint)) \
  X(void, GenVertexArrays, (GLsizei, GLuint*)) \
  X(void, BindVertexArray, (GLuint)) \
  X(void, DeleteVertexArrays, (GLsizei, const GLuint*)) \
  X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
  X(void, Clear, (GLbitfield)) \
  X(void, Enable, (GLenum)) \
  X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, Disable, (GLenum)) \
  X(void, GenFramebuffers, (GLsizei, GLuint*)) \
  X(void, DeleteFramebuffers, (GLsizei, const GLuint*)) \
  X(void, BindFramebuffer, (GLenum, GLuint)) \
  X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
  X(GLenum, CheckFramebufferStatus, (GLenum)) \
  X(void, CopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
  X(void, ClearBufferuiv, (GLenum, GLint, const GLuint*)) \
  X(void, DrawArrays, (GLenum, GLint, GLsizei))

namespace {

#define FF_GL_DECLARE(ret, name, args) ret (APIENTRY *name) args;
struct Gl { FF_GL_FUNCTIONS(FF_GL_DECLARE) } gl;
#undef FF_GL_DECLARE

SDL_GLContext context;
GLuint program, vao, image, palette;
GLuint sprite_program;
GLuint scene_fbo, scene_image, scene_draw_program, scene_present_program;
GLuint scene_scratch, scene_lut, scene_effect_program, atlas_batch_program;
std::uint64_t atlas_batch_draws=0;
VdGlPerformance performance;
std::unique_ptr<ff_gpu::PackedSpriteCache> packed_assets;
GLuint scene_lut_large, scene_lut_dummy;
std::vector<unsigned char> scene_lut_small_bytes, scene_lut_large_bytes;
GLuint scene_copy_source, scene_solid_mask;
struct GlyphEntry { unsigned texture=0; int w=0,h=0; std::vector<unsigned char> bytes; };
GlyphEntry scene_glyphs[256];
unsigned scene_glyph_next=0;
int scene_copy_w,scene_copy_h;
std::vector<unsigned char> scene_copy_bytes;
int scene_w, scene_h;
bool scene_active;
std::uint64_t scene_generation=1;
VdGlFrameTransfers frame_transfers;
GLint sprite_origin, sprite_extent, sprite_view;
GLint  u_size, u_sharp;
int    tex_w, tex_h;
unsigned char rgba[256*4];
int    palette_valid;
char   info[256];
char   error_text[512];
bool scene_glcheck_enabled=true;
bool scene_gl_error_pending=false;

#ifdef __EMSCRIPTEN__
EM_JS(int, vd_gl_url_glcheck_enabled, (), {
  const value = new URLSearchParams(location.search).get('glcheck');
  return value === '0' ? 0 : 1;
});
#endif

// Scene operations report success after queuing GL commands. The frame boundary
// checks the accumulated command stream once, avoiding a GPU synchronization per draw.
static bool scene_gl_commands_queued() { return true; }

// A triangle strip over the viewport; uv (0,0) is the top left of the picture.
const char *vertex_src =
  "out vec2 uv;\n"
  "void main() {\n"
  "  vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
  "  uv = vec2(p.x, 1.0 - p.y);\n"
  "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
  "}\n";

// px: one framebuffer pixel through the palette. sharp>=2 does in one pass what the SDL renderer
// path does in two: the framebuffer scaled up sharp times by nearest (texel j of the big picture is
// pixel j/sharp), then sampled bilinearly between the four big texels around the point.
const char *fragment_src =
  "uniform sampler2D image;\n"
  "uniform sampler2D palette;\n"
  "uniform vec2 size;\n"
  "uniform int sharp;\n"
  "in vec2 uv;\n"
  "out vec4 color;\n"
  "vec4 px(ivec2 t) {\n"
  "  t = clamp(t, ivec2(0), ivec2(size) - 1);\n"
  "  int i = int(texelFetch(image, t, 0).r * 255.0 + 0.5);\n"
  "  return texelFetch(palette, ivec2(i, 0), 0);\n"
  "}\n"
  "void main() {\n"
  "  if (sharp < 2) {\n"
  "    color = px(ivec2(floor(uv * size)));\n"
  "    return;\n"
  "  }\n"
  "  vec2 q = uv * size * float(sharp) - 0.5;\n"
  "  vec2 j = floor(q);\n"
  "  vec2 f = q - j;\n"
  "  ivec2 a = ivec2(j);\n"
  "  ivec2 b = a + 1;\n"
  "  a = ivec2(max(a.x, 0), max(a.y, 0)) / sharp;\n"
  "  b = b / sharp;\n"
  "  color = mix(mix(px(a), px(ivec2(b.x, a.y)), f.x),\n"
  "              mix(px(ivec2(a.x, b.y)), px(b), f.x), f.y);\n"
  "}\n";

// Prototype: draw an indexed sprite directly to the drawable, preserving fractional
// positions and the original hard-edged texels. Not yet the scene compositor.
// Exact nearest-texel index from 16.16 geometry (no float rounding, so CPU and
// GPU agree on ties): floor(d*n/e) for 0<=d<e. Fast path when e is a multiple
// of n (whole-pixel texels); otherwise restoring division over the bits of n.
#define FF_TEXEL_FN \
  "int texel_index(int d,int n,int e) {\n" \
  "  if (e%n==0) return d/(e/n);\n" \
  "  int q=0,r=0;\n" \
  "  for (int b=14;b>=0;--b) {\n" \
  "    q*=2; r*=2; if (((n>>b)&1)!=0) r+=d;\n" \
  "    if (r>=e) { r-=e; ++q; } if (r>=e) { r-=e; ++q; }\n" \
  "  }\n" \
  "  return q;\n" \
  "}\n" \
  "ivec2 center16(vec2 view) {\n" \
  "  return ivec2(int(gl_FragCoord.x)*65536+32768,(int(view.y)-1-int(gl_FragCoord.y))*65536+32768);\n" \
  "}\n"
const char *sprite_vertex_src =
  "uniform vec2 origin, extent, view;\n"
  "out vec2 uv;\n"
  "void main() {\n"
  "  uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
  // Rasterize one half pixel beyond each edge so a sample exactly on the
  // half-open left/top boundary is generated on every GL implementation.
  // Fragments are clipped back to the original quad in each fragment shader.
  "  vec2 p = (origin + uv * extent + (uv * 2.0 - 1.0) * sign(extent) * 0.5) / view;\n"
  "  gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);\n"
  "}\n";
const char *atlas_batch_vertex =
  "uniform vec4 quads[32], regions[32];\n"
  "uniform ivec4 quads16[32];\n"
  "uniform vec2 view;\n"
  "out vec2 uv;\n"
  "flat out vec4 region, quad;\n"
  "flat out ivec4 quad16;\n"
  "void main() {\n"
  "  uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
  "  vec4 q = quads[gl_InstanceID];\n"
  "  region = regions[gl_InstanceID]; quad = q; quad16 = quads16[gl_InstanceID];\n"
  "  vec2 p = (q.xy + uv * q.zw + (uv * 2.0 - 1.0) * sign(q.zw) * 0.5) / view;\n"
  "  gl_Position = vec4(p.x*2.0-1.0,1.0-p.y*2.0,0.0,1.0);\n"
  "}\n";
const char *atlas_batch_fragment =
  "uniform usampler2D sprite;\n"
  "in vec2 uv;\n"
  "flat in vec4 region, quad;\n"
  "flat in ivec4 quad16;\n"
  "uniform vec2 view;\n"
  FF_TEXEL_FN
  "layout(location=0) out uint index_out;\n"
  "void main() {\n"
  "  ivec2 n=ivec2(region.zw);\n"
  "  ivec2 c16=center16(view);\n"
  "  ivec2 lo=min(quad16.xy,quad16.xy+quad16.zw);\n"
  "  ivec2 ea=abs(quad16.zw);\n"
  "  ivec2 dd=c16-lo;\n"
  "  if(any(lessThan(dd,ivec2(0)))||any(greaterThanEqual(dd,ea))) discard;\n"
  "  ivec2 sample_pos=ivec2(texel_index(dd.x,n.x,ea.x),texel_index(dd.y,n.y,ea.y));\n"
  "  if(quad16.w<0) sample_pos.y=n.y-1-sample_pos.y;\n"
  "  ivec2 p=ivec2(region.xy)+sample_pos;\n"
  "  uvec2 t=texelFetch(sprite,p,0).rg;\n"
  "  if(t.g==0u) discard;\n"
  "  index_out=t.r;\n"
  "}\n";
const char *sprite_fragment_src =
  "uniform usampler2D sprite;\n"
  "uniform sampler2D palette;\n"
  "uniform vec2 origin, extent, view;\n"
  "out vec4 color;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(sprite, 0);\n"
  "  vec2 center=vec2(gl_FragCoord.x,view.y-gl_FragCoord.y);\n"
  "  vec2 low=min(origin,origin+extent), high=max(origin,origin+extent);\n"
  "  if(any(lessThan(center,low))||any(greaterThanEqual(center,high))) discard;\n"
  "  ivec2 p = clamp(ivec2(floor((center-low)*vec2(n)/abs(extent))), ivec2(0), n - 1);\n"
  "  if(extent.y<0.0) p.y=n.y-1-p.y;\n"
  "  uvec2 t = texelFetch(sprite, p, 0).rg;\n"
  "  if (t.g == 0u) discard;\n"
  "  color = texelFetch(palette, ivec2(int(t.r), 0), 0);\n"
  "}\n";

const char *header = "#version 330 core\n";

GLuint compile (GLenum type, const char *src)
{
  GLuint s = gl.CreateShader(type);
  const GLchar *parts[2] = {header, src};
  gl.ShaderSource(s, 2, parts, NULL);
  gl.CompileShader(s);
  GLint ok = 0;
  gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok)
  {
    char log[400] = "";
    gl.GetShaderInfoLog(s, sizeof(log), NULL, log);
    snprintf(error_text, sizeof(error_text), "%s shader: %s",
             type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
    gl.DeleteShader(s);
    return 0;
  }
  return s;
}

// Lazy and optional: failure must not disable the existing GL presentation.
bool init_sprite_program()
{
  if (sprite_program) return true;
  GLuint vs = compile(GL_VERTEX_SHADER, sprite_vertex_src);
  if (!vs) return false;
  GLuint fs = compile(GL_FRAGMENT_SHADER, sprite_fragment_src);
  if (!fs) { gl.DeleteShader(vs); return false; }
  GLuint p = gl.CreateProgram();
  gl.AttachShader(p, vs);
  gl.AttachShader(p, fs);
  gl.LinkProgram(p);
  gl.DeleteShader(vs);
  gl.DeleteShader(fs);
  GLint ok = 0;
  gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { gl.DeleteProgram(p); return false; }
  sprite_program = p;
  gl.UseProgram(p);
  gl.Uniform1i(gl.GetUniformLocation(p, "sprite"), 0);
  gl.Uniform1i(gl.GetUniformLocation(p, "palette"), 1);
  sprite_origin = gl.GetUniformLocation(p, "origin");
  sprite_extent = gl.GetUniformLocation(p, "extent");
  sprite_view = gl.GetUniformLocation(p, "view");
  gl.UseProgram(program);
  return true;
}

// Sample in unmirrored drawable coordinates, then reverse the selected row.
// Interpolated reversed UV chooses the opposite texel at exact center ties.
const char *scene_fragment =
  "uniform usampler2D sprite;\n"
  "uniform vec2 origin, extent, view;\n"
  "uniform vec2 atlas_origin, atlas_extent;\n"
  "uniform ivec2 origin16, extent16;\n"
  FF_TEXEL_FN
  "in vec2 uv;\n"
  "layout(location=0) out uint index_out;\n"
  "void main() {\n"
  "  ivec2 n = atlas_extent.x > 0.0 ? ivec2(atlas_extent) : textureSize(sprite, 0);\n"
  "  ivec2 c16=center16(view);\n"
  "  ivec2 lo=min(origin16,origin16+extent16);\n"
  "  ivec2 ea=abs(extent16);\n"
  "  ivec2 dd=c16-lo;\n"
  "  if(any(lessThan(dd,ivec2(0)))||any(greaterThanEqual(dd,ea))) discard;\n"
  "  ivec2 sample_pos=ivec2(texel_index(dd.x,n.x,ea.x),texel_index(dd.y,n.y,ea.y));\n"
  "  if(extent16.y<0) sample_pos.y=n.y-1-sample_pos.y;\n"
  "  ivec2 p=ivec2(atlas_origin)+sample_pos;\n"
  "  uvec2 t = texelFetch(sprite, p, 0).rg;\n"
  "  if (t.g == 0u) discard;\n"
  "  index_out = t.r;\n"
  "}\n";

const char *scene_effect_fragment =
  "uniform usampler2D sprite, previous, lut;\n"
  "uniform vec2 origin, extent, view;\n"
  "uniform vec2 atlas_origin, atlas_extent;\n"
  "uniform ivec2 origin16, extent16;\n"
  FF_TEXEL_FN
  "uniform int mode, constant_color;\n"
  "uniform vec2 copy_delta;\n"
  "uniform vec2 external_origin;\n"
  "uniform int transparent_index;\n"
  "in vec2 uv;\n"
  "layout(location=0) out uint index_out;\n"
  "void main() {\n"
  "  ivec2 n = atlas_extent.x > 0.0 ? ivec2(atlas_extent) : textureSize(sprite, 0);\n"
  "  ivec2 c16=center16(view);\n"
  "  ivec2 lo=min(origin16,origin16+extent16);\n"
  "  ivec2 ea=abs(extent16);\n"
  "  ivec2 dd=c16-lo;\n"
  "  if(any(lessThan(dd,ivec2(0)))||any(greaterThanEqual(dd,ea))) discard;\n"
  "  ivec2 sample_pos=ivec2(texel_index(dd.x,n.x,ea.x),texel_index(dd.y,n.y,ea.y));\n"
  "  if(extent16.y<0) sample_pos.y=n.y-1-sample_pos.y;\n"
  "  ivec2 atlas_p=ivec2(atlas_origin)+sample_pos;\n"
  "  uvec2 t = texelFetch(sprite, atlas_p, 0).rg;\n"
  "  if (mode == 8) { ivec2 p = ivec2(gl_FragCoord.xy); ivec2 q = ivec2(p.x, int(copy_delta.y)-1-p.y)+ivec2(external_origin); index_out=texelFetch(sprite,q,0).r; if (int(index_out)==transparent_index) discard; return; }\n"
  "  if (mode == 10) { index_out=t.r; if (int(index_out)==transparent_index) discard; return; }\n"
  "  if (t.g == 0u) discard;\n"
  "  int s = int(t.r);\n"
  "  if (mode == 1) { index_out = uint(constant_color); return; }\n"
  "  if (mode == 2) { index_out = texelFetch(lut, ivec2(s,0),0).r; return; }\n"
  "  if (mode == 4) { index_out = texelFetch(previous, ivec2(gl_FragCoord.xy)+ivec2(copy_delta),0).r; if (int(index_out)==transparent_index) discard; return; }\n"
  "  if (mode == 9) { int d = int(texelFetch(previous, ivec2(copy_delta),0).r); index_out = texelFetch(lut,ivec2(d,0),0).r; return; }\n"
  "  int d = int(texelFetch(previous, ivec2(gl_FragCoord.xy),0).r);\n"
  "  ivec2 q = mode == 3 ? ivec2(d,0) : (mode == 5 ? ivec2(d,s) : ivec2(s,d));\n"
  "  index_out = texelFetch(lut,q,0).r;\n"
  "}\n";

const char *scene_present_fragment =
  "uniform usampler2D scene;\n"
  "uniform sampler2D palette;\n"
  "in vec2 uv;\n"
  "out vec4 color;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(scene, 0);\n"
  "  ivec2 p = clamp(ivec2(floor(vec2(uv.x, 1.0-uv.y)*vec2(n))), ivec2(0), n-1);\n"
  "  color = texelFetch(palette, ivec2(int(texelFetch(scene,p,0).r),0),0);\n"
  "}\n";

// Uniform locations cached once per linked scene program; samplers are set at link time.
struct SceneLocs {
  GLint sprite=-1,atlas_origin=-1,atlas_extent=-1,origin=-1,extent=-1,view=-1,previous=-1,lut=-1,
        mode=-1,transparent_index=-1,copy_delta=-1,external_origin=-1,constant_color=-1,
        quads=-1,regions=-1,scene=-1,palette=-1,origin16=-1,extent16=-1,quads16=-1;
};
SceneLocs draw_loc, effect_loc, batch_loc, present_loc;

static void fill_locs(GLuint p, SceneLocs& l)
{
  auto u=[&](const char* n){ return gl.GetUniformLocation(p,n); };
  l.sprite=u("sprite"); l.atlas_origin=u("atlas_origin"); l.atlas_extent=u("atlas_extent");
  l.origin=u("origin"); l.extent=u("extent"); l.view=u("view"); l.previous=u("previous");
  l.lut=u("lut"); l.mode=u("mode"); l.transparent_index=u("transparent_index");
  l.copy_delta=u("copy_delta"); l.external_origin=u("external_origin");
  l.constant_color=u("constant_color"); l.quads=u("quads[0]"); l.regions=u("regions[0]");
  l.origin16=u("origin16"); l.extent16=u("extent16"); l.quads16=u("quads16[0]");
  l.scene=u("scene"); l.palette=u("palette");
  gl.UseProgram(p);
  if(l.sprite>=0) gl.Uniform1i(l.sprite,0);
  if(l.previous>=0) gl.Uniform1i(l.previous,2);
  if(l.lut>=0) gl.Uniform1i(l.lut,3);
  if(l.scene>=0) gl.Uniform1i(l.scene,0);
  if(l.palette>=0) gl.Uniform1i(l.palette,1);
}

GLuint link_scene_program(const char *vertex, const char *fragment, SceneLocs* locs)
{
  GLuint vs = compile(GL_VERTEX_SHADER, vertex);
  if (!vs) return 0;
  GLuint fs = compile(GL_FRAGMENT_SHADER, fragment);
  if (!fs) { gl.DeleteShader(vs); return 0; }
  GLuint p = gl.CreateProgram();
  gl.AttachShader(p, vs);
  gl.AttachShader(p, fs);
  gl.LinkProgram(p);
  gl.DeleteShader(vs);
  gl.DeleteShader(fs);
  GLint ok = 0;
  gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    gl.GetProgramInfoLog(p, sizeof(error_text), NULL, error_text);
    gl.DeleteProgram(p); return 0;
  }
  if(locs) { fill_locs(p,*locs); gl.UseProgram(program); }
  return p;
}

int fail (const char *what)
{
  if (what)
    snprintf(error_text, sizeof(error_text), "%s: %s", what, SDL_GetError());
  vd_gl_quit();
  return 0;
}

} // namespace

void vd_gl_set_checks(bool on) { scene_glcheck_enabled=on; }

void vd_gl_attributes (void)
{
  SDL_GL_ResetAttributes();
#ifdef __EMSCRIPTEN__
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);  // WebGL 2
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);  // gives 4.1 core, which has GLSL 3.30
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
}

static int rebuild_presentation();

int vd_gl_init (SDL_Window *window, const char **error)
{
#ifdef __EMSCRIPTEN__
  scene_glcheck_enabled=vd_gl_url_glcheck_enabled()!=0;
#endif
  scene_gl_error_pending=false;
  error_text[0] = 0;
  *error = error_text;
  context = SDL_GL_CreateContext(window);
  if (!context)
    return fail("cannot create the context");
  if (SDL_GL_MakeCurrent(window, context) != 0)
    return fail("cannot make the context current");
#define FF_GL_LOAD(ret, name, args) \
  gl.name = (ret (APIENTRY *) args)SDL_GL_GetProcAddress("gl" #name); \
  if (!gl.name) { snprintf(error_text, sizeof(error_text), "no gl" #name); return fail(NULL); }
  FF_GL_FUNCTIONS(FF_GL_LOAD)
#undef FF_GL_LOAD
  return rebuild_presentation();
}

static int rebuild_presentation()
{
  if(!context) return 0;
  const char *version = (const char*)gl.GetString(GL_VERSION);
  const char *renderer = (const char*)gl.GetString(GL_RENDERER);
  header = version && strstr(version, "OpenGL ES") ?
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp usampler2D;\n" :
    "#version 330 core\n";
#ifdef __EMSCRIPTEN__
  header = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp usampler2D;\n";
#endif
  snprintf(info, sizeof(info), "%s, %s", version ? version : "?", renderer ? renderer : "?");

  GLuint vs = compile(GL_VERTEX_SHADER, vertex_src);
  if (!vs)
    return fail(NULL);
  GLuint fs = compile(GL_FRAGMENT_SHADER, fragment_src);
  if (!fs)
  {
    gl.DeleteShader(vs);
    return fail(NULL);
  }
  program = gl.CreateProgram();
  gl.AttachShader(program, vs);
  gl.AttachShader(program, fs);
  gl.LinkProgram(program);
  gl.DeleteShader(vs);
  gl.DeleteShader(fs);
  GLint ok = 0;
  gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok)
  {
    char log[400] = "";
    gl.GetProgramInfoLog(program, sizeof(log), NULL, log);
    snprintf(error_text, sizeof(error_text), "link: %s", log);
    return fail(NULL);
  }
  gl.UseProgram(program);
  gl.Uniform1i(gl.GetUniformLocation(program, "image"), 0);
  gl.Uniform1i(gl.GetUniformLocation(program, "palette"), 1);
  u_size = gl.GetUniformLocation(program, "size");
  u_sharp = gl.GetUniformLocation(program, "sharp");
  gl.GenVertexArrays(1, &vao);  // the core profile draws only with one bound
  gl.BindVertexArray(vao);

  gl.GenTextures(1, &palette);
  gl.ActiveTexture(GL_TEXTURE1);
  gl.BindTexture(GL_TEXTURE_2D, palette);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  memset(rgba, 0, sizeof(rgba));
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  palette_valid = 0;
  gl.ActiveTexture(GL_TEXTURE0);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_BLEND);
  if (gl.GetError() != GL_NO_ERROR)
  {
    snprintf(error_text, sizeof(error_text), "GL error during setup");
    return fail(NULL);
  }
#ifndef __EMSCRIPTEN__
  SDL_GL_SetSwapInterval(1);  // vsync, as the renderer's SDL_RENDERER_PRESENTVSYNC
#endif
  // In a browser the swap does nothing: the canvas shows when the game waits for the next
  // animation frame (browser_next_frame), as with the SDL renderer.
  return 1;
}

static ff_gpu::SpriteCache &asset_cache()
{
  // Both canonical and diagnostic callers draw immediately after acquisition.
  // GL retains deleted textures for already-submitted draws; no queued CPU handles.
  static ff_gpu::SpriteCache cache(64u*1024u*1024u, vd_gl_sprite_create, vd_gl_sprite_free, true);
  return cache;
}

unsigned vd_gl_asset_texture(uint64_t id, uint64_t revision, const unsigned char *bytes,
                             size_t size, int w, int h)
{
  if (!context || w<=0 || h<=0) return 0;
  return asset_cache().get(id,revision,bytes,size,w,h);
}

const char* vd_gl_asset_error()
{
  static char diagnostic[256];
  const auto& cache=asset_cache();
  const char* reason=cache.failure();
  snprintf(diagnostic,sizeof(diagnostic),"%s (cache bytes=%llu budget=%llu)",
           !context?"no GL context":reason?reason:"invalid dimensions or unknown failure",
           static_cast<unsigned long long>(cache.bytes()),
           static_cast<unsigned long long>(cache.budget()));
  return diagnostic;
}

void vd_gl_asset_invalidate(uint64_t first, uint64_t count)
{
  if (!context) return;
  for (uint64_t i=0; i<count; ++i) {
    asset_cache().invalidate(first+i);
    if(packed_assets) packed_assets->invalidate(first+i);
  }
}

void vd_gl_asset_abandon()
{
  asset_cache().abandon();
}

void vd_gl_quit (void)
{
  if (context)
  {
    packed_assets.reset();
    if(gl.DeleteProgram && atlas_batch_program) gl.DeleteProgram(atlas_batch_program);
    asset_cache().clear();
    vd_gl_scene_free();
    if (gl.DeleteProgram && scene_draw_program) gl.DeleteProgram(scene_draw_program);
    if (gl.DeleteProgram && scene_present_program) gl.DeleteProgram(scene_present_program);
    if (gl.DeleteProgram && scene_effect_program) gl.DeleteProgram(scene_effect_program);
    vd_gl_free_texture();
    if (gl.DeleteTextures && palette)
      gl.DeleteTextures(1, &palette);
    if (gl.DeleteVertexArrays && vao)
      gl.DeleteVertexArrays(1, &vao);
    if (gl.DeleteProgram && program)
      gl.DeleteProgram(program);
    if (gl.DeleteProgram && sprite_program)
      gl.DeleteProgram(sprite_program);
    SDL_GL_DeleteContext(context);
  }
  context = NULL;
  scene_draw_program = scene_present_program = scene_effect_program = atlas_batch_program = 0;
  palette = vao = program = image = sprite_program = 0;
  tex_w = tex_h = 0;
  palette_valid = 0;
  memset(&gl, 0, sizeof(gl));
}

// The caller has detected context loss. Retire CPU-side names and scene
// generation without issuing GL commands against the lost context. SDL
// still owns the context wrapper; dispose of it before a new vd_gl_init.
void vd_gl_quit_lost()
{
  if (!context) return;
  const auto lost=context;
  context=NULL;
  if(packed_assets) packed_assets->abandon();
  packed_assets.reset();
  asset_cache().abandon();
  vd_gl_scene_free(); // context==NULL: reset bookkeeping without GL deletes
  vd_gl_quit();       // reset remaining names and function pointers
  SDL_GL_DeleteContext(lost);
}

bool vd_gl_context_lost()
{
#ifdef __EMSCRIPTEN__
  const auto handle=emscripten_webgl_get_current_context();
  return !handle || emscripten_is_webgl_context_lost(handle);
#else
  return !context;
#endif
}

// Only at an unbound frame boundary after restoration. Never delete old
// names in the restored context: they belong to its previous generation.
bool vd_gl_restore_presentation()
{
  if(!context || vd_gl_context_lost()) return false;
#ifdef __EMSCRIPTEN__
  // WebGL getError may still report the one-shot CONTEXT_LOST_WEBGL
  // after restoration. Consume only that notification, never unrelated errors.
  constexpr GLenum context_lost_webgl=0x9242;
  GLenum previous_error=gl.GetError();
  if(previous_error==context_lost_webgl) previous_error=gl.GetError();
  if(previous_error!=GL_NO_ERROR) {
    snprintf(error_text,sizeof(error_text),"GL error before context rebuild: 0x%x",unsigned(previous_error));
    return false;
  }
#endif
  const auto saved=context;
  context=nullptr;
  if(packed_assets) packed_assets->abandon();
  packed_assets.reset();
  asset_cache().abandon();
  vd_gl_scene_free();
  context=saved;
  scene_draw_program=scene_present_program=scene_effect_program=atlas_batch_program=0;
  palette=vao=program=image=sprite_program=0;
  tex_w=tex_h=0;
  palette_valid=0;
  return rebuild_presentation()!=0;
}

const char *vd_gl_info (void)
{
  return info;
}

void vd_gl_drawable_size (SDL_Window *window, int *w, int *h)
{
  SDL_GL_GetDrawableSize(window, w, h);
}

int vd_gl_texture (int w, int h)
{
  if (!context)
    return 0;
  vd_gl_free_texture();
  gl.GenTextures(1, &image);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);  // the shader does the filtering
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
  if (gl.GetError() != GL_NO_ERROR)
  {
    vd_gl_free_texture();
    return 0;
  }
  tex_w = w;
  tex_h = h;
  return 1;
}

void vd_gl_free_texture (void)
{
  if (image && gl.DeleteTextures)
    gl.DeleteTextures(1, &image);
  image = 0;
  tex_w = tex_h = 0;
}

void vd_gl_palette(const unsigned *argb)
{
  if (!context || !argb) return;
  unsigned char now[256*4];
  for (int i = 0; i < 256; i++)  // 0xAARRGGBB to R, G, B, A bytes
  {
    now[i*4+0] = (unsigned char)(argb[i] >> 16);
    now[i*4+1] = (unsigned char)(argb[i] >> 8);
    now[i*4+2] = (unsigned char)argb[i];
    now[i*4+3] = 255;
  }
  if (!palette_valid || memcmp(now, rgba, sizeof(rgba)))
  {
    memcpy(rgba, now, sizeof(rgba));
    palette_valid = 1;
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, palette);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    gl.ActiveTexture(GL_TEXTURE0);
  }
}

void vd_gl_upload (const unsigned char *buf, const unsigned *argb)
{
  if (!image) return;
  vd_gl_palette(argb);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, image);
  ++frame_transfers.legacy_uploads;
  frame_transfers.uploaded_pixels+=std::uint64_t(tex_w)*tex_h;
  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tex_w, tex_h, GL_RED, GL_UNSIGNED_BYTE, buf);
}

void vd_gl_draw (int out_w, int out_h, int dst_x, int dst_y, int dst_w, int dst_h, int sharp)
{
  if (!image)
    return;
  gl.Viewport(0, 0, out_w, out_h);
  gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.Viewport(dst_x, out_h - dst_y - dst_h, dst_w, dst_h);  // GL counts rows from the bottom
  gl.Uniform2f(u_size, (GLfloat)tex_w, (GLfloat)tex_h);
  gl.Uniform1i(u_sharp, sharp);
  ++performance.present_draws;
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// Checked CPU presentation only. Do not poll GL errors in the legacy hot path.
bool vd_gl_cpu_submission_ok()
{
  if (!context || !image || !palette || !program || !vao || !gl.GetError)
    return false;
  if (gl.GetError() == GL_NO_ERROR) return true;
  // A failed palette upload must be retried even if its bytes are unchanged.
  palette_valid = 0;
  return false;
}

void vd_gl_swap (SDL_Window *window)
{
  if(scene_glcheck_enabled && gl.GetError) {
    ++performance.gl_error_checks;
    const GLenum error=gl.GetError();
    if(error!=GL_NO_ERROR) {
      scene_gl_error_pending=true;
      snprintf(error_text,sizeof(error_text),"GL error at frame boundary: 0x%x",unsigned(error));
      SDL_LogError(SDL_LOG_CATEGORY_RENDER,"%s",error_text);
    }
  }
  SDL_GL_SwapWindow(window);
}

unsigned vd_gl_sprite_create(int w, int h, const unsigned char *index_coverage)
{
  if (!context || w <= 0 || h <= 0 || !index_coverage || !init_sprite_program())
    return 0;
  GLuint texture = 0;
  gl.GenTextures(1, &texture);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, texture);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  ++performance.sprite_uploads;
  performance.sprite_bytes+=std::uint64_t(w)*h*2;
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RG8UI, w, h, 0, GL_RG_INTEGER,
                GL_UNSIGNED_BYTE, index_coverage);
  gl.BindTexture(GL_TEXTURE_2D, image);
  if (gl.GetError() != GL_NO_ERROR)
  {
    if (texture) gl.DeleteTextures(1, &texture);
    return 0;
  }
  return texture;
}

void vd_gl_sprite_free(unsigned texture)
{
  if (context && texture) gl.DeleteTextures(1, &texture);
}

int vd_gl_sprite_draw(unsigned texture, float x, float y, float w, float h,
                      int view_w, int view_h)
{
  if (!context || !texture || !palette_valid || !sprite_program ||
      !(w > 0) || !(h > 0) || view_w <= 0 || view_h <= 0)
    return 0;
  // Caller sets the viewport; x/y are relative to its top-left corner.
  gl.UseProgram(sprite_program);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, texture);
  gl.Uniform2f(sprite_origin, x, y);
  gl.Uniform2f(sprite_extent, w, h);
  gl.Uniform2f(sprite_view, float(view_w), float(view_h));
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.UseProgram(program);
  return gl.GetError() == GL_NO_ERROR;
}

std::uint64_t vd_gl_scene_generation() { return scene_generation; }
bool vd_gl_scene_active() { return scene_active; }
VdGlFrameTransfers vd_gl_frame_transfers() { return frame_transfers; }

unsigned vd_gl_scene_cached_glyph(int w,int h,const unsigned char* pixels,std::size_t size)
{
  if(!scene_active || !pixels || w<=0 || h<=0 || w>8 || h>8 ||
     size!=std::size_t(w)*h*2) return 0;
  for(const auto& glyph:scene_glyphs)
    if(glyph.texture && glyph.w==w && glyph.h==h &&
       glyph.bytes.size()==size && std::equal(glyph.bytes.begin(),glyph.bytes.end(),pixels))
      return glyph.texture;
  std::vector<unsigned char> snapshot(pixels,pixels+size);
  const auto texture=vd_gl_sprite_create(w,h,pixels);
  if(!texture) return 0;
  auto& slot=scene_glyphs[scene_glyph_next++%256];
  vd_gl_sprite_free(slot.texture);
  slot.texture=texture; slot.w=w; slot.h=h; slot.bytes.swap(snapshot);
  return texture;
}

unsigned vd_gl_scene_cached_copy_source(int w,int h,const unsigned char* pixels,std::size_t size)
{
  if(!scene_active || !pixels || w<=0 || h<=0 ||
     size>8u*1024u*1024u || size%2 ||
     size/2/std::size_t(w)!=std::size_t(h) ||
     (size/2)%std::size_t(w)!=0) return 0;
  if(scene_copy_source && w==scene_copy_w && h==scene_copy_h &&
     size==scene_copy_bytes.size() &&
     std::equal(scene_copy_bytes.begin(),scene_copy_bytes.end(),pixels))
    return scene_copy_source;
  std::vector<unsigned char> snapshot(pixels,pixels+size);
  const auto texture=vd_gl_sprite_create(w,h,pixels);
  if(!texture) return 0;
  vd_gl_sprite_free(scene_copy_source);
  scene_copy_source=texture;
  scene_copy_w=w; scene_copy_h=h;
  scene_copy_bytes.swap(snapshot);
  return texture;
}

void vd_gl_scene_free()
{
  ++scene_generation;
  if (context && scene_fbo && gl.DeleteFramebuffers)
  {
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.DeleteFramebuffers(1, &scene_fbo);
  }
  if (context && scene_image && gl.DeleteTextures)
    gl.DeleteTextures(1, &scene_image);
  if (context && gl.DeleteTextures) {
    if (scene_scratch) gl.DeleteTextures(1, &scene_scratch);
    if (scene_lut) gl.DeleteTextures(1, &scene_lut);
    if (scene_lut_large) gl.DeleteTextures(1, &scene_lut_large);
    if (scene_lut_dummy) gl.DeleteTextures(1, &scene_lut_dummy);
  }
  for(auto& glyph:scene_glyphs) {
    vd_gl_sprite_free(glyph.texture);
    glyph=GlyphEntry{};
  }
  scene_glyph_next=0;
  vd_gl_sprite_free(scene_solid_mask);
  scene_solid_mask=0;
  vd_gl_sprite_free(scene_copy_source);
  scene_copy_source=0;
  scene_copy_w=scene_copy_h=0;
  std::vector<unsigned char>().swap(scene_copy_bytes);
  scene_scratch = scene_lut = scene_lut_large = scene_lut_dummy = 0;
  scene_lut_small_bytes.clear();
  scene_lut_large_bytes.clear();
  scene_fbo = scene_image = 0;
  scene_w = scene_h = 0;
  scene_active = false;
}

int vd_gl_scene_resize(int w, int h)
{
  if (!context || w <= 0 || h <= 0 || scene_active) return 0;
  if (scene_fbo && w == scene_w && h == scene_h) return 1;
  if (!scene_draw_program)
    scene_draw_program = link_scene_program(sprite_vertex_src, scene_fragment, &draw_loc);
  if (!scene_present_program)
    scene_present_program = link_scene_program(vertex_src, scene_present_fragment, &present_loc);
  if (!scene_draw_program || !scene_present_program) return 0;
  vd_gl_scene_free();
  gl.ActiveTexture(GL_TEXTURE0);
  gl.GenTextures(1, &scene_image);
  gl.BindTexture(GL_TEXTURE_2D, scene_image);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, w, h, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, NULL);
  gl.GenFramebuffers(1, &scene_fbo);
  gl.BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
  gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_image, 0);
  bool ok = scene_fbo && scene_image &&
    gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  gl.BindTexture(GL_TEXTURE_2D, image);
  if (gl.GetError() != GL_NO_ERROR || !ok) { vd_gl_scene_free(); return 0; }
  scene_w = w;
  scene_h = h;
  return 1;
}

// Seed an inactive scene from tightly packed top-down CPU indices.
int vd_gl_scene_seed(const unsigned char* pixels, int w, int h)
{
  if (!context || !scene_image || scene_active || !pixels || w!=scene_w || h!=scene_h) return 0;
  std::vector<unsigned char> bottom_up(std::size_t(w)*h);
  for (int y=0;y<h;++y)
    memcpy(bottom_up.data()+std::size_t(h-1-y)*w,pixels+std::size_t(y)*w,w);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,scene_image);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT,1);
  ++frame_transfers.scene_seeds;
  frame_transfers.uploaded_pixels+=std::uint64_t(w)*h;
  gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RED_INTEGER,GL_UNSIGNED_BYTE,bottom_up.data());
  gl.PixelStorei(GL_UNPACK_ALIGNMENT,4);
  gl.BindTexture(GL_TEXTURE_2D,image);
  return scene_gl_commands_queued();
}

// Both cleared and resumed passes establish the same raster state.
static void bind_indexed_scene()
{
  gl.BindFramebuffer(GL_FRAMEBUFFER,scene_fbo);
  gl.Viewport(0,0,scene_w,scene_h);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_DITHER);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_CULL_FACE);
}

int vd_gl_scene_begin_seeded()
{
  if (!context || !scene_fbo || scene_active) return 0;
  if(scene_gl_error_pending) { scene_gl_error_pending=false; return 0; }
  bind_indexed_scene();
  scene_active=true;
  return 1;
}

int vd_gl_scene_begin(unsigned color)
{
  if (!context || !scene_fbo || scene_active || color > 255) return 0;
  if(scene_gl_error_pending) { scene_gl_error_pending=false; return 0; }
  bind_indexed_scene();
  const GLuint value[4] = {color, 0, 0, 0};
  gl.ClearBufferuiv(GL_COLOR, 0, value);
  scene_active = true;
  return 1;
}

// 16.16 fixed point of a quad coordinate (exact for doubles that came from x16/65536).
// Limits keep the shader's 32-bit arithmetic exact.
static bool fixed16(double v,int& out,double limit)
{
  const double f=std::floor(v*65536.0+0.5);
  if(!(std::fabs(f)<limit)) return false;
  out=int(f); return true;
}
static bool quad16(double x,double y,double w,double h,int* o)
{
  return fixed16(x,o[0],1073741824.0)&&fixed16(y,o[1],1073741824.0)&&
         fixed16(w,o[2],536870912.0)&&fixed16(h,o[3],536870912.0);
}

static int scene_sprite_region(unsigned texture, double x, double y, double w, double h,
                               int ax,int ay,int aw,int ah)
{
  if (!scene_active || !texture || texture == scene_image || !(w > 0) || !(h > 0 || h < 0)) return 0;
  gl.UseProgram(scene_draw_program);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, texture);
  gl.Uniform2f(draw_loc.atlas_origin,float(ax),float(ay));
  gl.Uniform2f(draw_loc.atlas_extent,float(aw),float(ah));
  int q[4];
  if(!quad16(x,y,w,h,q)) return 0;
  gl.Uniform2f(draw_loc.origin, float(x), float(y));
  gl.Uniform2f(draw_loc.extent, float(w), float(h));
  gl.Uniform2i(draw_loc.origin16, q[0], q[1]);
  gl.Uniform2i(draw_loc.extent16, q[2], q[3]);
  gl.Uniform2f(draw_loc.view, float(scene_w), float(scene_h));
  ++performance.scene_draws;
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.UseProgram(program);
  return scene_gl_commands_queued();
}

int vd_gl_scene_sprite(unsigned texture,double x,double y,double w,double h)
{
  return scene_sprite_region(texture,x,y,w,h,0,0,0,0);
}

static unsigned atlas_create(int w,int h)
{
  if(!context||w<=0||h<=0) return 0;
  GLuint texture=0;
  gl.GenTextures(1,&texture);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,texture);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D,0,GL_RG8UI,w,h,0,GL_RG_INTEGER,GL_UNSIGNED_BYTE,nullptr);
  gl.BindTexture(GL_TEXTURE_2D,image);
  // Allocation failures surface at the frame boundary; don't block each draw.
  return texture;
}
static bool atlas_upload(unsigned texture,int x,int y,int w,int h,const unsigned char* bytes)
{
  if(!context||!texture||!bytes||w<=0||h<=0) return false;
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,texture);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT,1);
  ++performance.atlas_uploads;
  performance.atlas_bytes+=std::uint64_t(w)*h*2;
  gl.TexSubImage2D(GL_TEXTURE_2D,0,x,y,w,h,GL_RG_INTEGER,GL_UNSIGNED_BYTE,bytes);
  gl.BindTexture(GL_TEXTURE_2D,image);
  return scene_gl_commands_queued();
}

// Immediate submission: the handle is consumed before any subsequent cache
// lookup can recycle its page. GL orders later texture writes after this draw.
static unsigned atlas_asset(std::uint64_t id,std::uint64_t revision,
    const unsigned char* bytes,std::size_t size,int sw,int sh,
    ff_gpu::PackedSpriteCache::Handle& handle)
{
  if(!scene_active) return 0;
  if(!packed_assets) {
    GLint limit=0;
    gl.GetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    if(limit<=0) return 0;
    packed_assets=std::make_unique<ff_gpu::PackedSpriteCache>(
      1024,limit,16u*1024u*1024u,atlas_create,atlas_upload,vd_gl_sprite_free);
  }
  const auto hits=packed_assets->hits(),misses=packed_assets->misses();
  const bool ok=packed_assets->get(id,revision,bytes,size,sw,sh,handle);
  performance.atlas_hits+=packed_assets->hits()-hits;
  performance.atlas_misses+=packed_assets->misses()-misses;
  performance.atlas_peak=std::max(performance.atlas_peak,std::uint64_t(packed_assets->bytes()));
  if(!ok) return 0;
  return packed_assets->texture(handle);
}
int vd_gl_scene_atlas_sprite(std::uint64_t id,std::uint64_t revision,
    const unsigned char* bytes,std::size_t size,int sw,int sh,
    double x,double y,double w,double h)
{
  ff_gpu::PackedSpriteCache::Handle handle;
  const auto texture=atlas_asset(id,revision,bytes,size,sw,sh,handle);
  return texture && scene_sprite_region(texture,x,y,w,h,handle.x,handle.y,handle.w,handle.h);
}

// Submit only contiguous instances on one pinned page. The region array
// is per-instance; overlapping quads retain their original primitive order.
static int draw_atlas_batch(unsigned texture,const float* quads,const int* quads16,const float* regions,
                            int count,int cx,int cy,int cw,int ch)
{
  if(!atlas_batch_program)
    atlas_batch_program=link_scene_program(atlas_batch_vertex,atlas_batch_fragment,&batch_loc);
  if(!atlas_batch_program) return 0;
  gl.UseProgram(atlas_batch_program);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,texture);
  gl.Uniform2f(batch_loc.view,float(scene_w),float(scene_h));
  gl.Uniform4fv(batch_loc.quads,count,quads);
  gl.Uniform4iv(batch_loc.quads16,count,quads16);
  gl.Uniform4fv(batch_loc.regions,count,regions);
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  gl.Enable(GL_SCISSOR_TEST);
  ++performance.scene_draws;
  ++performance.batch_draws;
  performance.batch_instances+=count;
  gl.DrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,count);
  ++atlas_batch_draws;
  gl.Disable(GL_SCISSOR_TEST);
  gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  return scene_gl_commands_queued();
}
int vd_gl_scene_atlas_batch(const VdGlAtlasInstance* instances,int count,
                           int cx,int cy,int cw,int ch)
{
  if(!scene_active||!instances||count<=0||count>32||cx<0||cy<0||cw<=0||ch<=0||
     cx>scene_w||cy>scene_h||cw>scene_w-cx||ch>scene_h-cy) return 0;
  using Handle=ff_gpu::PackedSpriteCache::Handle;
  Handle pinned{};
  unsigned page=0;
  int used=0;
  float quads[128],regions[128];
  int quads16[128];
  // Release the pin on every exit, including allocation exceptions.
  struct PinGuard {
    Handle& handle;
    ~PinGuard() { if(handle.generation && packed_assets) packed_assets->release(handle); }
  } guard{pinned};
  auto flush=[&]() {
    if(!used) return true;
    const bool ok=draw_atlas_batch(page,quads,quads16,regions,used,cx,cy,cw,ch)!=0;
    packed_assets->release(pinned);
    pinned={}; used=0; page=0;
    return ok;
  };
  for(int i=0;i<count;++i) {
    const auto& c=instances[i];
    if(!(c.w>0)||!(c.h>0||c.h<0)) return 0;
    Handle region;
    auto texture=atlas_asset(c.id,c.revision,c.bytes,c.size,c.sw,c.sh,region);
    // A full pinned page may block allocation. Submit before retrying.
    if(!texture&&used) {
      if(!flush()) return 0;
      texture=atlas_asset(c.id,c.revision,c.bytes,c.size,c.sw,c.sh,region);
    }
    if(!texture) return 0;
    if(used&&texture!=page && !flush()) return 0;
    if(!used) {
      if(!packed_assets->pin(region)) return 0;
      pinned=region; page=texture;
    }
    const int k=used++*4;
    quads[k]=float(c.x); quads[k+1]=float(c.y); quads[k+2]=float(c.w); quads[k+3]=float(c.h);
    if(!quad16(c.x,c.y,c.w,c.h,quads16+k)) return 0;
    regions[k]=float(region.x); regions[k+1]=float(region.y);
    regions[k+2]=float(region.w); regions[k+3]=float(region.h);
  }
  return flush();
}
std::uint64_t vd_gl_atlas_batch_draws() { return atlas_batch_draws; }
VdGlPerformance vd_gl_performance() {
  auto snapshot=performance;
  snapshot.atlas_resident=packed_assets?packed_assets->bytes():0;
  return snapshot;
}

void vd_gl_scene_end()
{
  if (!scene_active) return;
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  scene_active = false;
}

const char* vd_gl_scene_error() { return error_text; }

int vd_gl_scene_read_indices(unsigned char* out, int w, int h)
{
  if (!context || !scene_fbo || scene_active || !out ||
      w != scene_w || h != scene_h) return 0;
  const char* version=reinterpret_cast<const char*>(gl.GetString(GL_VERSION));
  const bool es=version && strstr(version,"OpenGL ES");
  // Read into independent staging, then normalize GL bottom-up orientation.
  std::vector<unsigned char> bytes;
  std::vector<GLuint> rgba;
  if(es) rgba.resize(std::size_t(w)*h*4);
  else bytes.resize(std::size_t(w)*h);
  gl.BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
  gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
  ++frame_transfers.scene_readbacks;
  frame_transfers.readback_pixels+=std::uint64_t(w)*h;
  if(es) gl.ReadPixels(0,0,w,h,GL_RGBA_INTEGER,GL_UNSIGNED_INT,rgba.data());
  else gl.ReadPixels(0,0,w,h,GL_RED_INTEGER,GL_UNSIGNED_BYTE,bytes.data());
  gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  // Readback is an explicit diagnostic path and is not part of gameplay draws.
  if(gl.GetError()!=GL_NO_ERROR) return 0;
  for(int y=0;y<h;++y) {
    const auto offset=std::size_t(h-1-y)*w;
    if(es) for(int x=0;x<w;++x) out[std::size_t(y)*w+x]=static_cast<unsigned char>(rgba[4*(offset+x)]);
    else memcpy(out+std::size_t(y)*w,bytes.data()+offset,w);
  }
  return 1;
}

int vd_gl_scene_present(int out_w, int out_h, int x, int y, int w, int h)
{
  if (!context || !scene_fbo || scene_active || !palette_valid ||
      out_w <= 0 || out_h <= 0 || w <= 0 || h <= 0) return 0;
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  gl.Viewport(0, 0, out_w, out_h);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.Viewport(x, out_h-y-h, w, h);
  gl.UseProgram(scene_present_program);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, scene_image);
  ++performance.present_draws;
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.UseProgram(program);
  return scene_gl_commands_queued();
}

namespace {
void effect_texture(GLuint& name, int w, int h, const unsigned char* bytes)
{
  if (!name) gl.GenTextures(1,&name);
  gl.BindTexture(GL_TEXTURE_2D,name);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D,0,GL_R8UI,w,h,0,GL_RED_INTEGER,GL_UNSIGNED_BYTE,bytes);
}
}

static int scene_effect(unsigned texture, double x, double y, double w, double h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size,
                       int dx, int dy, int transparent, int ex=0, int ey=0,
                       int ax=0,int ay=0,int aw=0,int ah=0)
{
  if (!scene_active || !texture || texture == scene_image || !(w>0) || !(h>0 || h<0) ||
      color>255 || !(mode==1 || mode==2 || mode==3 || mode==4 || mode==5 || mode==6 || mode==8 || mode==9 || mode==10))
    return 0;
  const unsigned required = (mode==1 || mode==4 || mode==8 || mode==10) ? 0 : (mode<=3 || mode==9 ? 256 : 65536);
  if (lut_size!=required || (required && !lut)) return 0;
  if (!scene_effect_program)
    scene_effect_program=link_scene_program(sprite_vertex_src,scene_effect_fragment,&effect_loc);
  if (!scene_effect_program) return 0;
  // Always bind complete integer textures for all active samplers (WebGL validation).
  gl.ActiveTexture(GL_TEXTURE2);
  if (!scene_scratch) effect_texture(scene_scratch,scene_w,scene_h,NULL);
  else gl.BindTexture(GL_TEXTURE_2D,scene_scratch);
  if (mode==9) {
    // Snapshot exactly the sampled texel, at its original GL coordinates.
    ++performance.scratch_copies; ++performance.scratch_bytes;
    gl.CopyTexSubImage2D(GL_TEXTURE_2D,0,dx,dy,dx,dy,1,1);
  } else if (mode==3 || mode==4 || mode==5 || mode==6) {
    const auto region=ff_gpu::effectCopyBounds(scene_w,scene_h,x,y,w,h,
                                               mode==4?dx:0,mode==4?dy:0);
    if(region.w && region.h) {
      ++performance.scratch_copies;
      performance.scratch_bytes+=std::uint64_t(region.w)*region.h;
      gl.CopyTexSubImage2D(GL_TEXTURE_2D,0,region.x,region.y,
                           region.x,region.y,region.w,region.h);
    }
  }
  gl.ActiveTexture(GL_TEXTURE3);
  // Keep independent sampler-complete textures for each LUT size.
  // Never evict a real LUT merely because an intervening draw needs none.
  if(!required) {
    const unsigned char zero=0;
    if(!scene_lut_dummy) effect_texture(scene_lut_dummy,1,1,&zero);
    else gl.BindTexture(GL_TEXTURE_2D,scene_lut_dummy);
  } else {
    auto& name=required==256?scene_lut:scene_lut_large;
    auto& bytes=required==256?scene_lut_small_bytes:scene_lut_large_bytes;
    if(!name || bytes.size()!=required || !std::equal(bytes.begin(),bytes.end(),lut)) {
      bytes.clear();
      effect_texture(name,256,required==65536?256:1,lut);
      // Cache after issuing the upload; frame-boundary error checking reports GL failures.
      if(!name) {
        gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D,0);
        gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D,0);
        gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
        return 0;
      }
      bytes.assign(lut,lut+required);
    } else gl.BindTexture(GL_TEXTURE_2D,name);
  }
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,texture);
  bool ok = true;
  if (ok) {
    gl.UseProgram(scene_effect_program);
    gl.BindVertexArray(vao);
    gl.Uniform2f(effect_loc.atlas_origin,float(ax),float(ay));
    gl.Uniform2f(effect_loc.atlas_extent,float(aw),float(ah));
    gl.Uniform1i(effect_loc.mode,mode);
    gl.Uniform1i(effect_loc.transparent_index,transparent);
    gl.Uniform2f(effect_loc.copy_delta,float(dx),float(dy));
    gl.Uniform2f(effect_loc.external_origin,float(ex),float(ey));
    gl.Uniform1i(effect_loc.constant_color,int(color));
    int q[4];
    if(!quad16(x,y,w,h,q)) { gl.UseProgram(program); return 0; }
    gl.Uniform2f(effect_loc.origin,float(x),float(y));
    gl.Uniform2f(effect_loc.extent,float(w),float(h));
    gl.Uniform2i(effect_loc.origin16,q[0],q[1]);
    gl.Uniform2i(effect_loc.extent16,q[2],q[3]);
    gl.Uniform2f(effect_loc.view,float(scene_w),float(scene_h));
    ++performance.scene_draws;
  gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);
    ok=true;
  }
  gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D,0);
  gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D,0);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  return ok;
}

int vd_gl_scene_effect(unsigned texture, double x, double y, double w, double h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size)
{
  if (mode==0) return lut_size==0 && vd_gl_scene_sprite(texture,x,y,w,h);
  if (mode==4 || mode==8 || mode==9) return 0; // requires explicit backing coordinates
  return scene_effect(texture,x,y,w,h,mode,color,lut,lut_size,0,0,-1);
}

// Root-relative top-left clip; restore the pass's unscissored state even
// when shader setup or drawing fails.
int vd_gl_scene_effect_clipped(unsigned texture,double x,double y,double w,double h,
                       int mode,unsigned color,const unsigned char* lut,unsigned lut_size,
                       int cx,int cy,int cw,int ch)
{
  if(!scene_active || cx<0 || cy<0 || cw<0 || ch<0 ||
     cx>scene_w || cy>scene_h || cw>scene_w-cx || ch>scene_h-cy) return 0;
  if(!cw || !ch) return 1;
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  gl.Enable(GL_SCISSOR_TEST);
  const int ok=vd_gl_scene_effect(texture,x,y,w,h,mode,color,lut,lut_size);
  gl.Disable(GL_SCISSOR_TEST);
  return ok && scene_gl_commands_queued();
}

// Atlas regions are valid only for sprite-coverage operations. Copy modes
// keep their existing standalone addressing and destination snapshots.
int vd_gl_scene_atlas_effect_clipped(std::uint64_t id,std::uint64_t revision,
    const unsigned char* bytes,std::size_t size,int sw,int sh,
    double x,double y,double w,double h,int mode,unsigned color,
    const unsigned char* lut,unsigned lut_size,int cx,int cy,int cw,int ch)
{
  if(!scene_active || cx<0 || cy<0 || cw<0 || ch<0 ||
     cx>scene_w || cy>scene_h || cw>scene_w-cx || ch>scene_h-cy ||
     !(mode==0||mode==1||mode==2||mode==3||mode==5||mode==6)) return 0;
  const unsigned required=mode<=1?0:mode<=3?256:65536;
  if(lut_size!=required||(required&&!lut)||color>255||!(w>0)||!(h>0||h<0)) return 0;
  if(!cw||!ch) return 1;
  ff_gpu::PackedSpriteCache::Handle region;
  const auto texture=atlas_asset(id,revision,bytes,size,sw,sh,region);
  if(!texture) return 0;
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  gl.Enable(GL_SCISSOR_TEST);
  const int ok=mode==0?
    scene_sprite_region(texture,x,y,w,h,region.x,region.y,region.w,region.h):
    scene_effect(texture,x,y,w,h,mode,color,lut,lut_size,0,0,-1,0,0,
                 region.x,region.y,region.w,region.h);
  gl.Disable(GL_SCISSOR_TEST);
  return ok && scene_gl_commands_queued();
}

int vd_gl_scene_clear(unsigned color)
{
  if (!scene_active || color>255) return 0;
  const GLuint value[4]={color,0,0,0};
  gl.ClearBufferuiv(GL_COLOR,0,value);
  return scene_gl_commands_queued();
}

// All constant-coverage primitives share one immutable texture per scene.
static unsigned solid_mask()
{
  if(!scene_active) return 0;
  if(!scene_solid_mask) {
    const unsigned char pixel[2]={0,1};
    scene_solid_mask=vd_gl_sprite_create(1,1,pixel);
  }
  return scene_solid_mask;
}

int vd_gl_scene_rectangle(int x,int y,int w,int h,unsigned color,const unsigned char* tool)
{
  if (!scene_active || color>255) return 0;
  if (w<=0 || h<=0) return 1;
  const unsigned mask=solid_mask();
  if (!mask) return 0;
  int ok=vd_gl_scene_effect(mask,float(x),float(y),float(w),float(h),
                            tool?3:1,color,tool,tool?256:0);
  return ok;
}

int vd_gl_scene_sampled_effect(int x,int y,int w,int h,int sx,int sy,const unsigned char* lut)
{
  if(!scene_active || !lut || x<0 || y<0 || w<=0 || h<=0 ||
     w>scene_w || h>scene_h || x>scene_w-w || y>scene_h-h ||
     sx<0 || sy<0 || sx>=scene_w || sy>=scene_h) return 0;
  const unsigned mask=solid_mask();
  return mask && scene_effect(mask,float(x),float(y),float(w),float(h),
                             9,0,lut,256,sx,scene_h-1-sy,-1);
}

int vd_gl_scene_plot(int x,int y,int block,unsigned color,bool checked)
{
  if (!scene_active || block<=0 || color>255) return 0;
  if (x<0 || y<0 || block>scene_w || block>scene_h ||
      x>scene_w-block || y>scene_h-block) return checked?1:0;
  return vd_gl_scene_rectangle(x,y,block,block,color,nullptr);
}

// Resolved top-left coordinates on the same tightly packed scene. Reject
// potentially dependent aliases before drawing, rather than snapshotting them.
int vd_gl_scene_shcopy(unsigned mask,int x,int y,int w,int h,int sx,int sy)
{
  if (!scene_active || !mask || w<=0 || h<=0) return 0;
  if (x<0 || y<0 || sx<0 || sy<0 || w>scene_w || h>scene_h ||
      x>scene_w-w || sx>scene_w-w || y>scene_h-h || sy>scene_h-h) return 0;
  if (x==sx && y==sy) return 1;
  if (x<sx+w && sx<x+w && y<sy+h && sy<y+h) return 0;
  return scene_effect(mask,float(x),float(y),float(w),float(h),4,0,nullptr,0,sx-x,y-sy,-1);
}

// Snapshot copy: one draw samples the pre-command indexed scene.
int vd_gl_scene_copy_snapshot(int sx,int sy,int x,int y,int w,int h,int transparent)
{
  if (!scene_active || transparent < -1 || transparent > 255 ||
      w<0 || h<0 || sx<0 || sy<0 || x<0 || y<0 ||
      w>scene_w || h>scene_h || sx>scene_w-w || x>scene_w-w ||
      sy>scene_h-h || y>scene_h-h) return 0;
  if (!w || !h || (sx==x && sy==y)) return 1;
  const unsigned mask=solid_mask();
  if (!mask) return 0;
  int ok=scene_effect(mask,float(x),float(y),float(w),float(h),4,0,nullptr,0,sx-x,y-sy,transparent);
  return ok;
}

int vd_gl_scene_copy(int sx,int sy,int x,int y,int w,int h,int transparent)
{
  if (!scene_active || transparent < -1 || transparent > 255) return 0;
  if (w<=0 || h<=0) return 1;
  // This adapter accepts only in-bounds source rectangles. Destination is clipped.
  if (sx<0 || sy<0 || w>scene_w || h>scene_h || sx>scene_w-w || sy>scene_h-h) return 0;
  if (x<=-w || y<=-h || x>=scene_w || y>=scene_h) return 1;
  if (x<0) { sx-=x; w+=x; x=0; }
  if (y<0) { sy-=y; h+=y; y=0; }
  if (w>scene_w-x) w=scene_w-x;
  if (h>scene_h-y) h=scene_h-y;
  if (x==sx && y==sy) return 1;
  const bool overlap=x<sx+w && sx<x+w && y<sy+h && sy<y+h;
  // The canonical CPU backend uses memmove for unkeyed rows. Snapshot
  // the entire row before writing; keyed copies retain left-to-right order.
  const unsigned mask=solid_mask();
  if (!mask) return 0;
  int ok=1;
  if (!overlap) {
    ok=scene_effect(mask,float(x),float(y),float(w),float(h),4,0,nullptr,0,sx-x,y-sy,transparent);
  } else {
    // CPU visits rows top-to-bottom; transparent same-row overlap also
    // visits columns left-to-right. Snapshot before each dependent operation.
    for (int j=0;j<h && ok;++j) {
      if (sy==y && transparent!=-1) {
        for (int i=0;i<w && ok;++i)
          ok=scene_effect(mask,float(x+i),float(y+j),1,1,4,0,nullptr,0,sx-x,y-sy,transparent);
      } else {
        ok=scene_effect(mask,float(x),float(y+j),float(w),1,4,0,nullptr,0,sx-x,y-sy,transparent);
      }
    }
  }
  return ok;
}

int vd_gl_scene_read_indices(unsigned char* output,std::size_t size)
{
  if (!scene_active || !output || size!=std::size_t(scene_w)*scene_h) return 0;
  vd_gl_scene_end();
  const int ok=vd_gl_scene_read_indices(output,scene_w,scene_h);
  gl.BindFramebuffer(GL_FRAMEBUFFER,scene_fbo);
  scene_active=true;
  return ok;
}

int vd_gl_scene_shcopy_rle(const unsigned char* data,std::size_t size,
                          int width,int height,int x,int y,int k,bool mirror,
                          int clip_x,int clip_y,int clip_w,int clip_h,std::int64_t offset)
{
  if (!scene_active) return 0;
  std::vector<ff_gpu::CopySpan> spans;
  if (!ff_gpu::shcopy_spans(data,size,width,height,x,y,k,mirror,
                           scene_w,scene_h,clip_x,clip_y,clip_w,clip_h,offset,spans)) return 0;
  if (!offset || spans.empty()) return 1;
  const unsigned mask=solid_mask();
  if (!mask) return 0;
  int ok=1;
  for (const auto& span:spans) {
    for (int i=0;i<span.count && ok;++i) {
      int dx=span.x+i;
      auto source=std::int64_t(span.y)*scene_w+dx+offset;
      int sx=int(source%scene_w), sy=int(source/scene_w);
      ok=scene_effect(mask,float(dx),float(span.y),1,1,4,0,nullptr,0,sx-dx,span.y-sy,-1);
    }
    if (!ok) break;
  }
  return ok;
}

int vd_gl_scene_native_shcopy(const unsigned char* data,std::size_t size,
    int width,int height,double x,double y,double w,double h,bool mirror,
    int clip_x,int clip_y,int clip_w,int clip_h,int source_dx,int source_dy)
{
  if(!scene_active) return 0;
  std::vector<ff_gpu::CopySpan> spans;
  if(!ff_gpu::native_shcopy_spans(data,size,width,height,x,y,w,h,mirror,
       scene_w,scene_h,clip_x,clip_y,clip_w,clip_h,source_dx,source_dy,spans)) return 0;
  if((!source_dx&&!source_dy)||spans.empty()) return 1;
  const unsigned mask=solid_mask();
  if(!mask) return 0;
  for(const auto& span:spans)
    for(int i=0;i<span.count;++i)
      if(!scene_effect(mask,float(span.x+i),float(span.y),1,1,4,0,nullptr,0,
                        source_dx,-source_dy,-1)) return 0;
  return 1;
}

// Independent packed source, nearest index sampling in native geometry.
int vd_gl_scene_copy_scaled(unsigned source,double x,double y,double w,double h,
                            int cx,int cy,int cw,int ch,int transparent)
{
  if(!scene_active||!source||source==scene_image||source==scene_scratch||
     !(w>0)||!(h>0)||transparent < -1||transparent>255||
     cx<0||cy<0||cw<0||ch<0||cx>scene_w||cy>scene_h||
     cw>scene_w-cx||ch>scene_h-cy) return 0;
  if(!cw||!ch) return 1;
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  gl.Enable(GL_SCISSOR_TEST);
  const int ok=scene_effect(source,x,y,w,h,10,0,nullptr,0,0,0,transparent);
  gl.Disable(GL_SCISSOR_TEST);
  return ok && scene_gl_commands_queued();
}

int vd_gl_scene_copy_texture(unsigned source,int source_w,int source_h,
                             int sx,int sy,int x,int y,int w,int h,int transparent)
{
  if (!scene_active || !source || source==scene_image || source==scene_scratch ||
      source_w<=0 || source_h<=0 || transparent < -1 || transparent > 255) return 0;
  if (w<=0 || h<=0) return 1;
  if (sx<0 || sy<0 || w>source_w || h>source_h ||
      sx>source_w-w || sy>source_h-h) return 0;
  if (x<=-w || y<=-h || x>=scene_w || y>=scene_h) return 1;
  if (x<0) { sx-=x; w+=x; x=0; }
  if (y<0) { sy-=y; h+=y; y=0; }
  if (w>scene_w-x) w=scene_w-x;
  if (h>scene_h-y) h=scene_h-y;
  return scene_effect(source,float(x),float(y),float(w),float(h),8,0,nullptr,0,
                      0,scene_h,transparent,sx-x,sy-y);
}
