// Mods: gl. See 1sp_gl.h. Every GL function comes from SDL_GL_GetProcAddress, so nothing links
// against a GL library on the desktop (Windows' opengl32.dll exports only GL 1.1 anyway).

#include "1sp_gl.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_atlas.h"
#include <array>
#include "1sp_gpu_lut_cache.h"
#include <memory>
#include <unordered_map>
#include <string>
#include "1sp_gpu_effects.h"
#include "1sp_gpu_geometry.h"
#include "1sp_gpu_sparse.h"
#include <vector>
#include <SDL.h>
#include <SDL_opengl.h>
#include <string.h>
#include <stdio.h>
#include <algorithm>
#include <cmath>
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
  X(void, BlendEquation, (GLenum)) \
  X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
  X(void, GenBuffers, (GLsizei, GLuint*)) \
  X(void, DeleteBuffers, (GLsizei, const GLuint*)) \
  X(void, BindBuffer, (GLenum, GLuint)) \
  X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum)) \
  X(void, EnableVertexAttribArray, (GLuint)) \
  X(void, VertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void*)) \
  X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
  X(void, VertexAttribDivisor, (GLuint, GLuint)) \
  X(void, GenTextures, (GLsizei, GLuint*)) \
  X(void, DeleteTextures, (GLsizei, const GLuint*)) \
  X(void, BindTexture, (GLenum, GLuint)) \
  X(void, ActiveTexture, (GLenum)) \
  X(void, TexParameteri, (GLenum, GLenum, GLint)) \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
  X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
  X(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
  X(void, TexSubImage3D, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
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
GLuint scene_scratch, scene_lut, scene_effect_program;
VdGlPerformance performance;
GLuint scene_lut_large, scene_lut_dummy;
std::vector<unsigned char> scene_lut_small_bytes, scene_lut_large_bytes;
constexpr int lut_atlas_rows=512;
GLuint scene_lut_atlas;
ff_gpu::LutAtlasCache<lut_atlas_rows> lut_atlas_cache;
std::weak_ptr<const ff_render::LutVersion> large_lut_version;

// GL names belong to the context, not the size or lifetime of a scene.
void release_lut_textures()
{
  if(context && gl.DeleteTextures) {
    const GLuint names[]={scene_lut,scene_lut_large,scene_lut_dummy,scene_lut_atlas};
    gl.DeleteTextures(4,names);
  }
  scene_lut=scene_lut_large=scene_lut_dummy=scene_lut_atlas=0;
  scene_lut_small_bytes.clear();
  scene_lut_large_bytes.clear();
  lut_atlas_cache.clear();
  large_lut_version.reset();
}
GLuint scene_copy_source, scene_solid_mask;
struct GlyphEntry { unsigned texture=0; int w=0,h=0; std::vector<unsigned char> bytes; };
GlyphEntry scene_glyphs[256];
unsigned scene_glyph_next=0;
int scene_copy_w,scene_copy_h;
std::vector<unsigned char> scene_copy_bytes;
int scene_w, scene_h;
bool scene_active;
// A cleared pass can be initialized by the first full-screen tile draw.
int tile_initial_index=-1;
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
// The experimental compositor is implemented after the immediate GL helpers.
void tile_flush();
bool rgb_enabled=false, rgb_sparse_enabled=true;
void rgb_clear(unsigned color);
int rgb_present(int out_w,int out_h,int x,int y,int w,int h);
int rgb_read_indices(unsigned char* out,int w,int h);
void tile_reset();
void tile_invalidate(uint64_t first,uint64_t count);

#ifdef __EMSCRIPTEN__
EM_JS(int, profile_js_enabled, (), {
  const p=Module['ffProfiler']; return p ? (p.detail ? 2 : 1) : 0;
});
EM_JS(void, profile_js_begin, (), { Module['ffProfiler'].begin(); });
EM_JS(void, profile_js_render, (), { Module['ffProfiler'].render(); });
EM_JS(void, profile_js_tile_begin, (int kind), { Module['ffProfiler'].tileBegin(kind); });
EM_JS(void, profile_js_tile_end, (), { Module['ffProfiler'].tileEnd(); });
EM_JS(void, profile_js_abandon, (), { if(Module['ffProfiler']) Module['ffProfiler'].abandon(); });
EM_JS(void, profile_js_finish, (const char* json), { Module['ffProfiler'].finish(JSON.parse(UTF8ToString(json))); });
EM_JS(int, vd_gl_url_rgb_enabled, (), {
  // Palette loading also calls this before video initialization in headless Node.
  return typeof location !== 'undefined' && new URLSearchParams(location.search).get('renderer') !== 'indexed' ? 1 : 0;
});
EM_JS(int, vd_gl_url_rgb_sparse_enabled, (), {
  return typeof location === 'undefined' || new URLSearchParams(location.search).get('rgb_sparse') !== '0' ? 1 : 0;
});
EM_JS(int, vd_gl_url_tiled_enabled, (), {
  return new URLSearchParams(location.search).get('tiled') === '0' ? 0 : 1;
});
EM_JS(int, vd_gl_url_glcheck_enabled, (), {
  const value = new URLSearchParams(location.search).get('glcheck');
  return value === '0' ? 0 : 1;
});
#endif

struct ProfileFrame {
  bool active=false;
  double sim=0,prepare=0,display=0,lists=0,upload=0,snapshot=0,submit=0;
  double cpuPhases[static_cast<int>(VdGlCpuPhase::count)]{};
  uint64_t rgbInstances=0,rgbInstanceBytes=0,rgbCoveredPixels=0,rleHits=0,rleMisses=0,rleScanBytes=0;
  uint64_t rgbSparseSavedPixels=0,rgbSparseCropped=0,rgbSparseSplit=0,rgbSparseEmpty=0,rgbSparseFractional=0;
  unsigned maxTile=0,atlasResets=0,lutResets=0,modes[7]={};
  unsigned sampled=0,sampledDepthFlushes=0,copyDepthFlushes=0;
  unsigned tileCapacityFlushes=0,copyFallbacks=0,tileExternalCopies=0;
  uint64_t coveredPixels=0,candidatePixels=0;
  VdGlPerformance before{};
};
ProfileFrame profile_frame;
bool profile_enabled=false, profile_detail_enabled=false;
// Detailed diagnostics are deliberately isolated from the normal benchmark.
// Per-frame maps own their labels and never retain game-object pointers.
struct ObjectProfile {
  unsigned calls=0;
  double transform=0,draw=0;
};
struct AssetProfile {
  std::string name;
  int phase=-1,mirror=0;
  uint64_t calls=0,pixels=0,sourceTexels=0,sourceCovered=0;
  double estimatedCovered=0;
};
std::unordered_map<std::string,ObjectProfile> profile_objects;
std::unordered_map<uint64_t,AssetProfile> profile_assets;
std::array<AssetProfile,4> profile_primitives; // glyph, external copy, rectangle, sampled effect
void profile_asset_draw(AssetProfile& a,uint64_t pixels,uint64_t sourceTexels,uint64_t covered){
  ++a.calls; a.pixels+=pixels; a.sourceTexels+=sourceTexels; a.sourceCovered+=covered;
  a.estimatedCovered+=sourceTexels?double(pixels)*double(covered)/double(sourceTexels):double(pixels);
}
std::string profile_json_quote(const std::string& value) {
  std::string out="\"";
  for(unsigned char c:value) {
    if(c=='"' || c=='\\') { out+='\\'; out+=char(c); }
    else if(c<32 || c>=127) {
      char escape[7]; snprintf(escape,sizeof(escape),"\\u%04x",unsigned(c)); out+=escape;
    } else out+=char(c);
  }
  out+='"'; return out;
}
std::string profile_detail_json() {
  std::string out=",\"objectTypes\":[";
  bool comma=false;
  for(const auto& item:profile_objects) {
    if(comma) out+=','; comma=true;
    char n[160];
    snprintf(n,sizeof(n),",\"calls\":%u,\"transformMs\":%.5f,\"drawMs\":%.5f}",item.second.calls,item.second.transform,item.second.draw);
    out+="{\"key\":"+profile_json_quote(item.first)+n;
  }
  out+="],\"assets\":[";
  // Include all submitted asset variants in detail mode, so sums over the
  // exported ring are exact (the covered estimate itself is approximate).
  comma=false;
  auto emit=[&](uint64_t id,const AssetProfile& a,const char* fallback){
    if(!a.calls) return;
    if(comma) out+=','; comma=true;
    char n[320];
    snprintf(n,sizeof(n),",\"phase\":%d,\"mirror\":%d,\"calls\":%llu,\"candidatePixels\":%llu,\"sourceTexels\":%llu,\"sourceCovered\":%llu,\"estimatedCovered\":%.1f}",a.phase,a.mirror,
      (unsigned long long)a.calls,(unsigned long long)a.pixels,(unsigned long long)a.sourceTexels,(unsigned long long)a.sourceCovered,a.estimatedCovered);
    out+="{\"id\":"+profile_json_quote(std::to_string(id))+",\"name\":"+profile_json_quote(a.name.empty()?fallback:a.name)+n;
  };
  for(const auto& item:profile_assets) emit(item.first,item.second,"unnamed sprite");
  const char* names[]={"glyph","external copy","rectangle","sampled effect"};
  for(size_t i=0;i<profile_primitives.size();++i) emit(0,profile_primitives[i],names[i]);
  out+="]"; return out;
}
double profile_clock() {
#ifdef __EMSCRIPTEN__
  return emscripten_get_now();
#else
  return double(SDL_GetPerformanceCounter())*1000.0/SDL_GetPerformanceFrequency();
#endif
}
void profile_tile_begin(int kind) {
#ifdef __EMSCRIPTEN__
  if(profile_frame.active) profile_js_tile_begin(kind);
#else
  (void)kind;
#endif
}
void profile_tile_end() {
#ifdef __EMSCRIPTEN__
  if(profile_frame.active) profile_js_tile_end();
#endif
}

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
  "uniform int mode, constant_color, lut_row;\n"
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
  "  if (mode == 2) { index_out = texelFetch(lut, ivec2(s,lut_row),0).r; return; }\n"
  "  if (mode == 4) { index_out = texelFetch(previous, ivec2(gl_FragCoord.xy)+ivec2(copy_delta),0).r; if (int(index_out)==transparent_index) discard; return; }\n"
  "  if (mode == 9) { int d = int(texelFetch(previous, ivec2(copy_delta),0).r); index_out = texelFetch(lut,ivec2(d,lut_row),0).r; return; }\n"
  "  int d = int(texelFetch(previous, ivec2(gl_FragCoord.xy),0).r);\n"
  "  ivec2 q = mode == 3 ? ivec2(d,lut_row) : (mode == 5 ? ivec2(d,s) : ivec2(s,d));\n"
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
  GLint sprite=-1,atlas_origin=-1,atlas_extent=-1,origin=-1,extent=-1,view=-1,previous=-1,lut=-1,lut_row=-1,
        mode=-1,transparent_index=-1,copy_delta=-1,external_origin=-1,constant_color=-1,
        quads=-1,regions=-1,scene=-1,palette=-1,origin16=-1,extent16=-1,quads16=-1;
};
SceneLocs draw_loc, effect_loc, present_loc;

static void fill_locs(GLuint p, SceneLocs& l)
{
  auto u=[&](const char* n){ return gl.GetUniformLocation(p,n); };
  l.sprite=u("sprite"); l.atlas_origin=u("atlas_origin"); l.atlas_extent=u("atlas_extent");
  l.origin=u("origin"); l.extent=u("extent"); l.view=u("view"); l.previous=u("previous");
  l.lut=u("lut"); l.lut_row=u("lut_row"); l.mode=u("mode"); l.transparent_index=u("transparent_index");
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

bool vd_gl_profile_enabled() { return profile_enabled; }
double vd_gl_profile_cpu_begin() {
  return profile_frame.active?profile_clock():-1;
}
void vd_gl_profile_cpu_end(VdGlCpuPhase phase,double start) {
  if(profile_frame.active && start>=0)
    profile_frame.cpuPhases[static_cast<int>(phase)]+=profile_clock()-start;
}
void vd_gl_profile_rle_size(bool hit,size_t bytes) {
  if(!profile_frame.active) return;
  if(hit) ++profile_frame.rleHits;
  else { ++profile_frame.rleMisses; profile_frame.rleScanBytes+=bytes; }
}
bool vd_gl_profile_detail_active() { return profile_detail_enabled && profile_frame.active; }
void vd_gl_profile_object(const char* type,int priority,bool shadow,double transform_ms,double draw_ms){
  if(!vd_gl_profile_detail_active()) return;
  auto& a=profile_objects[std::string(type?type:"unknown")+"|"+std::to_string(priority)+(shadow?"|shadow":"|object")];
  ++a.calls; a.transform+=transform_ms; a.draw+=draw_ms;
}
void vd_gl_profile_asset_name(uint64_t id,const char* name,int phase,int mirror){
  if(!vd_gl_profile_detail_active()) return;
  auto& a=profile_assets[id];
  if(a.name.empty() && name) a.name=name;
  a.phase=phase; a.mirror=mirror;
}
void vd_gl_profile_begin() {
#ifdef __EMSCRIPTEN__
  if(!profile_enabled) return;
  profile_frame=ProfileFrame{};
  if(profile_detail_enabled) {
    profile_objects.clear(); profile_assets.clear();
    profile_primitives={};
  }
  profile_frame.active=true;
  profile_frame.before=performance;
  profile_js_begin();
#endif
}
void vd_gl_profile_render(double sim_ms) {
#ifdef __EMSCRIPTEN__
  if(!profile_frame.active) return;
  profile_frame.sim=sim_ms;
  if(context && !vd_gl_context_lost()) profile_js_render();
#else
  (void)sim_ms;
#endif
}
void vd_gl_profile_display(double prepare_ms,double display_ms) {
  if(profile_frame.active) { profile_frame.prepare=prepare_ms; profile_frame.display=display_ms; }
}
void vd_gl_profile_finish() {
#ifdef __EMSCRIPTEN__
  if(!profile_frame.active) return;
  profile_frame.active=false;
  const auto& p=profile_frame;
  const auto& b=p.before;
  char json[4096];
  snprintf(json,sizeof(json),
    "{\"simMs\":%.4f,\"prepareMs\":%.4f,\"displayMs\":%.4f,\"listMs\":%.4f,\"uploadMs\":%.4f,"
    "\"snapshotSubmitMs\":%.4f,\"drawSubmitMs\":%.4f,\"maxTileSprites\":%u,\"atlasResets\":%u,\"lutResets\":%u,\"atlasPageEvictions\":%llu,\"atlasEvictionFlushes\":%llu,\"atlasLateUploads\":%llu,"
    "\"tileModes\":[%u,%u,%u,%u,%u,%u,%u],\"tileSampled\":%u,\"sampledDepthFlushes\":%u,\"copyDepthFlushes\":%u,\"tileCapacityFlushes\":%u,\"copyFallbacks\":%u,\"tileExternalCopies\":%u,\"candidatePixels\":%llu,\"batchPixels\":%llu,"
    "\"draws\":%llu,\"presentDraws\":%llu,\"twoDrawCalls\":%s,\"batches\":%llu,\"sprites\":%llu,\"references\":%llu,\"dataBytes\":%llu,"
    "\"spriteUploads\":%llu,\"spriteBytes\":%llu,\"lutUploads\":%llu,\"lutBytes\":%llu,"
    "\"scratchCopies\":%llu,\"scratchBytes\":%llu,\"width\":%d,\"height\":%d,\"tiled\":%s,"
    "\"acquireMs\":%.5f,\"paletteMs\":%.5f,\"gatherMs\":%.5f,\"terrainMs\":%.5f,\"objectsMs\":%.5f,\"hudMs\":%.5f,"
    "\"rgbFlushMs\":%.5f,\"rgbPresentMs\":%.5f,\"rgbInstances\":%llu,\"rgbInstanceBytes\":%llu,\"rgbCoveredPixels\":%llu,"
    "\"rleSizeHits\":%llu,\"rleSizeMisses\":%llu,\"rleScanBytes\":%llu,\"renderer\":\"%s\","
    "\"rgbSparseEnabled\":%s,\"rgbSparseSavedPixels\":%llu,\"rgbSparseCropped\":%llu,\"rgbSparseSplit\":%llu,\"rgbSparseEmpty\":%llu,\"rgbSparseFractionalFallbacks\":%llu}",
    p.sim,p.prepare,p.display,p.lists,p.upload,p.snapshot,p.submit,p.maxTile,p.atlasResets,p.lutResets,
    (unsigned long long)(performance.atlas_page_evictions-b.atlas_page_evictions),
    (unsigned long long)(performance.atlas_eviction_flushes-b.atlas_eviction_flushes),
    (unsigned long long)(performance.atlas_late_uploads-b.atlas_late_uploads),
    p.modes[0],p.modes[1],p.modes[2],p.modes[3],p.modes[4],p.modes[5],p.modes[6],p.sampled,p.sampledDepthFlushes,p.copyDepthFlushes,p.tileCapacityFlushes,p.copyFallbacks,p.tileExternalCopies,
    (unsigned long long)p.candidatePixels,(unsigned long long)p.coveredPixels,
    (unsigned long long)(performance.scene_draws-b.scene_draws),(unsigned long long)(performance.present_draws-b.present_draws),
    (performance.scene_draws-b.scene_draws==1 && performance.present_draws-b.present_draws==1)?"true":"false",
    (unsigned long long)(performance.tile_batches-b.tile_batches),
    (unsigned long long)(performance.tile_sprites-b.tile_sprites),(unsigned long long)(performance.tile_references-b.tile_references),
    (unsigned long long)(performance.tile_data_bytes-b.tile_data_bytes),(unsigned long long)(performance.sprite_uploads-b.sprite_uploads),
    (unsigned long long)(performance.sprite_bytes-b.sprite_bytes),(unsigned long long)(performance.lut_uploads-b.lut_uploads),
    (unsigned long long)(performance.lut_uploaded_bytes-b.lut_uploaded_bytes),(unsigned long long)(performance.scratch_copies-b.scratch_copies),
    (unsigned long long)(performance.scratch_bytes-b.scratch_bytes),scene_w,scene_h,vd_gl_tiled_enabled()?"true":"false",
    p.cpuPhases[0],p.cpuPhases[1],p.cpuPhases[2],p.cpuPhases[3],p.cpuPhases[4],p.cpuPhases[5],p.cpuPhases[6],p.cpuPhases[7],
    (unsigned long long)p.rgbInstances,(unsigned long long)p.rgbInstanceBytes,(unsigned long long)p.rgbCoveredPixels,
    (unsigned long long)p.rleHits,(unsigned long long)p.rleMisses,(unsigned long long)p.rleScanBytes,rgb_enabled?"rgb":"indexed",
    rgb_sparse_enabled?"true":"false",(unsigned long long)p.rgbSparseSavedPixels,(unsigned long long)p.rgbSparseCropped,
    (unsigned long long)p.rgbSparseSplit,(unsigned long long)p.rgbSparseEmpty,(unsigned long long)p.rgbSparseFractional);
  if(profile_detail_enabled) {
    std::string full(json);
    if(!full.empty() && full.back()=='}') {
      full.pop_back(); full+=profile_detail_json(); full+='}';
      profile_js_finish(full.c_str());
    } else profile_js_finish(json);
  } else profile_js_finish(json);
#endif
}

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
  const int ok=rebuild_presentation();
  if(ok) {
#ifdef __EMSCRIPTEN__
    rgb_enabled=vd_gl_rgb_requested();
    rgb_sparse_enabled=vd_gl_url_rgb_sparse_enabled()!=0;
    vd_gl_set_tiled(rgb_enabled || vd_gl_url_tiled_enabled()!=0);
    const int profiling=profile_js_enabled();
    profile_enabled=profiling!=0;
    profile_detail_enabled=profiling==2;
#else
    const char* tiled=SDL_getenv("FF_TILED");
    const char* sparse=SDL_getenv("FF_RGB_SPARSE");
    rgb_enabled=vd_gl_rgb_requested();
    rgb_sparse_enabled=!sparse || strcmp(sparse,"0")!=0;
    vd_gl_set_tiled(rgb_enabled || !tiled || strcmp(tiled,"0")!=0);
#endif
  }
  return ok;
}

bool vd_gl_rgb_requested()
{
#ifdef __EMSCRIPTEN__
  static const bool requested=vd_gl_url_rgb_enabled()!=0;
#else
  static const bool requested=[] { const char* r=SDL_getenv("FF_RENDERER"); return !r || strcmp(r,"indexed")!=0; }();
#endif
  return requested;
}

static int rebuild_presentation()
{
  if(!context) return 0;
  const char *version = (const char*)gl.GetString(GL_VERSION);
  const char *renderer = (const char*)gl.GetString(GL_RENDERER);
  header = version && strstr(version, "OpenGL ES") ?
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp usampler2D;\nprecision highp usampler2DArray;\nprecision highp isampler2D;\n" :
    "#version 330 core\n";
#ifdef __EMSCRIPTEN__
  header = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp usampler2D;\nprecision highp usampler2DArray;\nprecision highp isampler2D;\n";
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
  tile_invalidate(first,count);
  for (uint64_t i=0; i<count; ++i) {
    asset_cache().invalidate(first+i);
  }
}

void vd_gl_asset_abandon()
{
  asset_cache().abandon();
}

void vd_gl_quit (void)
{
  release_lut_textures(); // also abandon names when the context has been lost
  if (context)
  {
    asset_cache().clear();
    tile_reset();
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
  scene_draw_program = scene_present_program = scene_effect_program = 0;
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
#ifdef __EMSCRIPTEN__
  if(profile_enabled) profile_js_abandon();
  profile_frame.active=false;
#endif
  if (!context) return;
  const auto lost=context;
  context=NULL;
  asset_cache().abandon();
  tile_reset();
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
#ifdef __EMSCRIPTEN__
  if(profile_enabled) profile_js_abandon();
  profile_frame.active=false;
#endif
  context=nullptr;
  asset_cache().abandon();
  tile_reset();
  vd_gl_scene_free();
  context=saved;
  scene_draw_program=scene_present_program=scene_effect_program=0;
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
      release_lut_textures(); // never trust a possibly failed LUT upload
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
  tile_flush(); // atlas, LUT and batch textures are independent of drawable size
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
  scene_scratch = 0;
  scene_fbo = scene_image = 0;
  scene_w = scene_h = 0;
  scene_active = false;
}

int vd_gl_scene_resize(int w, int h)
{
  if (!context || w <= 0 || h <= 0 || scene_active) return 0;
  if (scene_fbo && w == scene_w && h == scene_h) return 1;
  if (!rgb_enabled && !scene_draw_program)
    scene_draw_program = link_scene_program(sprite_vertex_src, scene_fragment, &draw_loc);
  if (!rgb_enabled && !scene_present_program)
    scene_present_program = link_scene_program(vertex_src, scene_present_fragment, &present_loc);
  if (!rgb_enabled && (!scene_draw_program || !scene_present_program)) return 0;
  vd_gl_scene_free();
  gl.ActiveTexture(GL_TEXTURE0);
  gl.GenTextures(1, &scene_image);
  gl.BindTexture(GL_TEXTURE_2D, scene_image);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D, 0, rgb_enabled?GL_RGBA8:GL_R8UI, w, h, 0,
                rgb_enabled?GL_RGBA:GL_RED_INTEGER, GL_UNSIGNED_BYTE, NULL);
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
  tile_initial_index=-1;
  scene_active=true;
  return 1;
}

int vd_gl_scene_begin(unsigned color)
{
  if (!context || !scene_fbo || scene_active || color > 255) return 0;
  if(scene_gl_error_pending) { scene_gl_error_pending=false; return 0; }
  bind_indexed_scene();
  tile_initial_index=(rgb_enabled||vd_gl_tiled_enabled())?int(color):-1;
  if(tile_initial_index<0) {
    const GLuint value[4] = {color, 0, 0, 0};
    gl.ClearBufferuiv(GL_COLOR, 0, value);
  }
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
  if(rgb_enabled) return 0;
  tile_flush();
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

VdGlPerformance vd_gl_performance() {
  auto snapshot=performance;
  snapshot.lut_resident=lut_atlas_cache.resident()+(large_lut_version.expired()?0:1);
  return snapshot;
}

void vd_gl_scene_end()
{
  if (!scene_active) return;
  tile_flush();
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  scene_active = false;
}

const char* vd_gl_scene_error() { return error_text; }

int vd_gl_scene_read_indices(unsigned char* out, int w, int h)
{
  if (!context || !scene_fbo || scene_active || !out ||
      w != scene_w || h != scene_h) return 0;
  if(rgb_enabled) return rgb_read_indices(out,w,h);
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
  if(rgb_enabled) return rgb_present(out_w,out_h,x,y,w,h);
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
                       int ax=0,int ay=0,int aw=0,int ah=0,
                       const ff_render::LutHandle& resource={})
{
  if(rgb_enabled) return 0; // no integer compositor fallback on an RGB target
  tile_flush();
  if (!scene_active || !texture || texture == scene_image || !(w>0) || !(h>0 || h<0) ||
      color>255 || !(mode==1 || mode==2 || mode==3 || mode==4 || mode==5 || mode==6 || mode==8 || mode==9 || mode==10))
    return 0;
  const unsigned required = (mode==1 || mode==4 || mode==8 || mode==10) ? 0 : (mode<=3 || mode==9 ? 256 : 65536);
  if (lut_size!=required || (required && !lut) ||
      (resource && (!required || resource->bytes.size()!=required || resource->bytes.data()!=lut))) return 0;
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
  int lut_row=0;
  GLuint selected=0;
  bool uploaded=false;
  // Keep the diagnostic raw-data path separate from registered small LUTs.
  if(!required) {
    const unsigned char zero=0;
    if(!scene_lut_dummy) effect_texture(scene_lut_dummy,1,1,&zero);
    selected=scene_lut_dummy;
  } else if(resource && required==256) {
    ++performance.lut_requests;
    if(!scene_lut_atlas) effect_texture(scene_lut_atlas,256,lut_atlas_rows,nullptr);
    selected=scene_lut_atlas;
    if(selected) {
      gl.BindTexture(GL_TEXTURE_2D,selected);
      const auto slot=lut_atlas_cache.resolve(resource);
      lut_row=int(slot.row);
      if(!slot.row) ++performance.lut_overflows;
      if(slot.upload) {
        gl.TexSubImage2D(GL_TEXTURE_2D,0,0,lut_row,256,1,GL_RED_INTEGER,GL_UNSIGNED_BYTE,lut);
        uploaded=true;
      }
    }
  } else if(resource) {
    ++performance.lut_requests;
    if(!scene_lut_large || large_lut_version.lock()!=resource) {
      if(!scene_lut_large) effect_texture(scene_lut_large,256,256,lut);
      else {
        gl.BindTexture(GL_TEXTURE_2D,scene_lut_large);
        gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,256,256,GL_RED_INTEGER,GL_UNSIGNED_BYTE,lut);
      }
      large_lut_version=resource;
      scene_lut_large_bytes.clear();
      uploaded=true;
    }
    selected=scene_lut_large;
  } else {
    ++performance.lut_requests;
    auto& name=required==256?scene_lut:scene_lut_large;
    auto& bytes=required==256?scene_lut_small_bytes:scene_lut_large_bytes;
    if(!name || bytes.size()!=required || !std::equal(bytes.begin(),bytes.end(),lut)) {
      bytes.clear();
      if(required==65536) large_lut_version.reset();
      if(!name) effect_texture(name,256,required==65536?256:1,lut);
      else {
        gl.BindTexture(GL_TEXTURE_2D,name);
        gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,256,required==65536?256:1,
                         GL_RED_INTEGER,GL_UNSIGNED_BYTE,lut);
      }
      if(name) bytes.assign(lut,lut+required);
      uploaded=true;
    }
    selected=name;
  }
  if(!selected) {
    gl.BindTexture(GL_TEXTURE_2D,0);
    gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D,0);
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
    return 0;
  }
  gl.BindTexture(GL_TEXTURE_2D,selected);
  if(required) {
    if(uploaded) { ++performance.lut_uploads; performance.lut_uploaded_bytes+=required; }
    else ++performance.lut_cache_hits;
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
    gl.Uniform1i(effect_loc.lut_row,lut_row);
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
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size,
                       const ff_render::LutHandle& resource)
{
  if (mode==0) return lut_size==0 && !resource && vd_gl_scene_sprite(texture,x,y,w,h);
  if (mode==4 || mode==8 || mode==9) return 0; // requires explicit backing coordinates
  return scene_effect(texture,x,y,w,h,mode,color,lut,lut_size,0,0,-1,0,0,0,0,0,0,resource);
}

// Root-relative top-left clip; restore the pass's unscissored state even
// when shader setup or drawing fails.
int vd_gl_scene_effect_clipped(unsigned texture,double x,double y,double w,double h,
                       int mode,unsigned color,const unsigned char* lut,unsigned lut_size,
                       int cx,int cy,int cw,int ch,const ff_render::LutHandle& resource)
{
  if(!scene_active || cx<0 || cy<0 || cw<0 || ch<0 ||
     cx>scene_w || cy>scene_h || cw>scene_w-cx || ch>scene_h-cy) return 0;
  if(!cw || !ch) return 1;
  tile_flush();
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  gl.Enable(GL_SCISSOR_TEST);
  const int ok=vd_gl_scene_effect(texture,x,y,w,h,mode,color,lut,lut_size,resource);
  gl.Disable(GL_SCISSOR_TEST);
  return ok && scene_gl_commands_queued();
}

// Keep the tiled renderer next to its immediate reference implementation.
#include "1sp_gl_tiles.h"

int vd_gl_scene_clear(unsigned color)
{
  tile_flush();
  if (!scene_active || color>255) return 0;
  if(rgb_enabled) rgb_clear(color);
  else { const GLuint value[4]={color,0,0,0}; gl.ClearBufferuiv(GL_COLOR,0,value); }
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

int vd_gl_scene_rectangle(int x,int y,int w,int h,unsigned color,const unsigned char* tool,
                          const ff_render::LutHandle& resource)
{
  if (!scene_active || color>255) return 0;
  if (w<=0 || h<=0) return 1;
  const unsigned mask=solid_mask();
  if (!mask) return 0;
  int ok=vd_gl_scene_effect(mask,float(x),float(y),float(w),float(h),
                            tool?3:1,color,tool,tool?256:0,resource);
  return ok;
}

int vd_gl_scene_sampled_effect(int x,int y,int w,int h,int sx,int sy,const unsigned char* lut,
                               const ff_render::LutHandle& resource)
{
  if(!scene_active || !lut || x<0 || y<0 || w<=0 || h<=0 ||
     w>scene_w || h>scene_h || x>scene_w-w || y>scene_h-h ||
     sx<0 || sy<0 || sx>=scene_w || sy>=scene_h) return 0;
  const unsigned mask=solid_mask();
  return mask && scene_effect(mask,float(x),float(y),float(w),float(h),
                             9,0,lut,256,sx,scene_h-1-sy,-1,0,0,0,0,0,0,resource);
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
  if(tile_ordered_spans(spans,offset)) return 1;
  if(profile_frame.active && vd_gl_tiled_enabled()) ++profile_frame.copyFallbacks;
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

int vd_gl_scene_shcopy_spans(const unsigned char* data,std::size_t size,
    int width,int height,double x,double y,double w,double h,bool mirror,
    int clip_x,int clip_y,int clip_w,int clip_h,int source_dx,int source_dy)
{
  if(!scene_active) return 0;
  std::vector<ff_gpu::CopySpan> spans;
  if(!ff_gpu::scene_shcopy_spans(data,size,width,height,x,y,w,h,mirror,
       scene_w,scene_h,clip_x,clip_y,clip_w,clip_h,source_dx,source_dy,spans)) return 0;
  if((!source_dx&&!source_dy)||spans.empty()) return 1;
  if(tile_ordered_spans(spans,int64_t(source_dy)*scene_w+source_dx)) return 1;
  if(profile_frame.active && vd_gl_tiled_enabled()) ++profile_frame.copyFallbacks;
  const unsigned mask=solid_mask();
  if(!mask) return 0;
  for(const auto& span:spans)
    for(int i=0;i<span.count;++i)
      if(!scene_effect(mask,float(span.x+i),float(span.y),1,1,4,0,nullptr,0,
                        source_dx,-source_dy,-1)) return 0;
  return 1;
}

// Independent packed source, nearest index sampling in scene geometry.
int vd_gl_scene_copy_scaled(unsigned source,double x,double y,double w,double h,
                            int cx,int cy,int cw,int ch,int transparent)
{
  if(!scene_active||!source||source==scene_image||source==scene_scratch||
     !(w>0)||!(h>0)||transparent < -1||transparent>255||
     cx<0||cy<0||cw<0||ch<0||cx>scene_w||cy>scene_h||
     cw>scene_w-cx||ch>scene_h-cy) return 0;
  if(!cw||!ch) return 1;
  tile_flush();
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
