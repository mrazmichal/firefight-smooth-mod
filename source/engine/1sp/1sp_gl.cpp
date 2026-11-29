// Mods: gl. See 1sp_gl.h. Every GL function comes from SDL_GL_GetProcAddress, so nothing links
// against a GL library on the desktop (Windows' opengl32.dll exports only GL 1.1 anyway).

#include "1sp_gl.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <algorithm>
#include <limits>

#ifndef APIENTRY
#define APIENTRY
#endif

#define FF_GL_FUNCTIONS(X) \
  X(GLenum, GetError, (void)) \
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
  X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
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
int scene_w, scene_h;
bool scene_active;
// Immutable font textures, indexed by font family and byte character.
struct UiGlyph { GLuint texture; unsigned char coverage[64]; };
UiGlyph ui_glyphs[2][256];
GLuint ui_solid;
GLint sprite_origin, sprite_extent, sprite_view;
GLint  u_size, u_sharp;
int    tex_w, tex_h;
unsigned char rgba[256*4];
int    palette_valid;
char   info[256];
char   error_text[512];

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
const char *sprite_vertex_src =
  "uniform vec2 origin, extent, view;\n"
  "out vec2 uv;\n"
  "void main() {\n"
  "  uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
  "  vec2 p = (origin + uv * extent) / view;\n"
  "  gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);\n"
  "}\n";
const char *sprite_fragment_src =
#ifdef __EMSCRIPTEN__
  "precision highp usampler2D;\n"
#endif
  "uniform usampler2D sprite;\n"
  "uniform sampler2D palette;\n"
  "in vec2 uv;\n"
  "out vec4 color;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(sprite, 0);\n"
  "  ivec2 p = clamp(ivec2(floor(uv * vec2(n))), ivec2(0), n - 1);\n"
  "  uvec2 t = texelFetch(sprite, p, 0).rg;\n"
  "  if (t.g == 0u) discard;\n"
  "  color = texelFetch(palette, ivec2(int(t.r), 0), 0);\n"
  "}\n";

#ifdef __EMSCRIPTEN__
const char *header = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
const char *header = "#version 330 core\n";
#endif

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

const char *scene_fragment =
#ifdef __EMSCRIPTEN__
  "precision highp usampler2D;\n"
#endif
  "uniform usampler2D sprite;\n"
  "in vec2 uv;\n"
  "layout(location=0) out uint index_out;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(sprite, 0);\n"
  "  uvec2 t = texelFetch(sprite, clamp(ivec2(floor(uv * vec2(n))), ivec2(0), n-1), 0).rg;\n"
  "  if (t.g == 0u) discard;\n"
  "  index_out = t.r;\n"
  "}\n";

const char *scene_effect_fragment =
#ifdef __EMSCRIPTEN__
  "precision highp usampler2D;\n"
#endif
  "uniform usampler2D sprite, previous, lut;\n"
  "uniform int mode, constant_color;\n"
  "in vec2 uv;\n"
  "layout(location=0) out uint index_out;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(sprite, 0);\n"
  "  uvec2 t = texelFetch(sprite, clamp(ivec2(floor(uv * vec2(n))), ivec2(0), n-1), 0).rg;\n"
  "  if (t.g == 0u) discard;\n"
  "  int s = int(t.r);\n"
  "  if (mode == 1) { index_out = uint(constant_color); return; }\n"
  "  if (mode == 2) { index_out = texelFetch(lut, ivec2(s,0),0).r; return; }\n"
  "  int d = int(texelFetch(previous, ivec2(gl_FragCoord.xy),0).r);\n"
  "  ivec2 q = mode == 3 ? ivec2(d,0) : (mode == 5 ? ivec2(d,s) : ivec2(s,d));\n"
  "  index_out = texelFetch(lut,q,0).r;\n"
  "}\n";

const char *scene_present_fragment =
#ifdef __EMSCRIPTEN__
  "precision highp usampler2D;\n"
#endif
  "uniform usampler2D scene;\n"
  "uniform sampler2D palette;\n"
  "in vec2 uv;\n"
  "out vec4 color;\n"
  "void main() {\n"
  "  ivec2 n = textureSize(scene, 0);\n"
  "  ivec2 p = clamp(ivec2(floor(vec2(uv.x, 1.0-uv.y)*vec2(n))), ivec2(0), n-1);\n"
  "  color = texelFetch(palette, ivec2(int(texelFetch(scene,p,0).r),0),0);\n"
  "}\n";

GLuint link_scene_program(const char *vertex, const char *fragment)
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
  if (!ok) { gl.DeleteProgram(p); return 0; }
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

int vd_gl_init (SDL_Window *window, const char **error)
{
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
  const char *version = (const char*)gl.GetString(GL_VERSION);
  const char *renderer = (const char*)gl.GetString(GL_RENDERER);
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

void vd_gl_quit (void)
{
  if (context)
  {
    vd_gl_scene_free();
    if (gl.DeleteTextures) {
      for (auto& family : ui_glyphs) for (auto& glyph : family)
        if (glyph.texture) gl.DeleteTextures(1, &glyph.texture);
      if (ui_solid) gl.DeleteTextures(1, &ui_solid);
    }
    memset(ui_glyphs, 0, sizeof(ui_glyphs));
    ui_solid = 0;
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
  memset(&gl, 0, sizeof(gl));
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
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void vd_gl_swap (SDL_Window *window)
{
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

void vd_gl_scene_free()
{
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
  }
  scene_scratch = scene_lut = 0;
  scene_fbo = scene_image = 0;
  scene_w = scene_h = 0;
  scene_active = false;
}

int vd_gl_scene_resize(int w, int h)
{
  if (!context || w <= 0 || h <= 0 || scene_active) return 0;
  if (scene_fbo && w == scene_w && h == scene_h) return 1;
  if (!scene_draw_program)
    scene_draw_program = link_scene_program(sprite_vertex_src, scene_fragment);
  if (!scene_present_program)
    scene_present_program = link_scene_program(vertex_src, scene_present_fragment);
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

int vd_gl_scene_begin(unsigned color)
{
  if (!context || !scene_fbo || scene_active || color > 255) return 0;
  gl.BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
  gl.Viewport(0, 0, scene_w, scene_h);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_DITHER);
  gl.Disable(GL_SCISSOR_TEST);
  const GLuint value[4] = {color, 0, 0, 0};
  gl.ClearBufferuiv(GL_COLOR, 0, value);
  if (gl.GetError() != GL_NO_ERROR) { gl.BindFramebuffer(GL_FRAMEBUFFER, 0); return 0; }
  scene_active = true;
  return 1;
}

int vd_gl_scene_sprite(unsigned texture, float x, float y, float w, float h)
{
  if (!scene_active || !texture || texture == scene_image || !(w > 0) || !(h > 0)) return 0;
  gl.UseProgram(scene_draw_program);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, texture);
  gl.Uniform1i(gl.GetUniformLocation(scene_draw_program, "sprite"), 0);
  gl.Uniform2f(gl.GetUniformLocation(scene_draw_program, "origin"), x, y);
  gl.Uniform2f(gl.GetUniformLocation(scene_draw_program, "extent"), w, h);
  gl.Uniform2f(gl.GetUniformLocation(scene_draw_program, "view"), float(scene_w), float(scene_h));
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.UseProgram(program);
  return gl.GetError() == GL_NO_ERROR;
}

void vd_gl_scene_end()
{
  if (!scene_active) return;
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  scene_active = false;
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
  gl.Uniform1i(gl.GetUniformLocation(scene_present_program, "scene"), 0);
  gl.Uniform1i(gl.GetUniformLocation(scene_present_program, "palette"), 1);
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.BindTexture(GL_TEXTURE_2D, image);
  gl.UseProgram(program);
  return gl.GetError() == GL_NO_ERROR;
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

int vd_gl_scene_effect(unsigned texture, float x, float y, float w, float h,
                       int mode, unsigned color, const unsigned char* lut, unsigned lut_size)
{
  if (!scene_active || !texture || texture == scene_image || !(w>0) || !(h>0) ||
      color>255 || !(mode==1 || mode==2 || mode==3 || mode==5 || mode==6))
    return 0;
  const unsigned required = mode==1 ? 0 : (mode<=3 ? 256 : 65536);
  if (lut_size!=required || (required && !lut)) return 0;
  if (!scene_effect_program)
    scene_effect_program=link_scene_program(sprite_vertex_src,scene_effect_fragment);
  if (!scene_effect_program) return 0;
  // Always bind complete integer textures for all active samplers (WebGL validation).
  gl.ActiveTexture(GL_TEXTURE2);
  if (!scene_scratch) effect_texture(scene_scratch,scene_w,scene_h,NULL);
  else gl.BindTexture(GL_TEXTURE_2D,scene_scratch);
  if (mode==3 || mode==5 || mode==6)
    gl.CopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,scene_w,scene_h);
  gl.ActiveTexture(GL_TEXTURE3);
  unsigned char zero=0;
  effect_texture(scene_lut,required ? 256 : 1,required==65536 ? 256 : 1,required ? lut : &zero);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,texture);
  bool ok = gl.GetError()==GL_NO_ERROR;
  if (ok) {
    gl.UseProgram(scene_effect_program);
    gl.BindVertexArray(vao);
    gl.Uniform1i(gl.GetUniformLocation(scene_effect_program,"sprite"),0);
    gl.Uniform1i(gl.GetUniformLocation(scene_effect_program,"previous"),2);
    gl.Uniform1i(gl.GetUniformLocation(scene_effect_program,"lut"),3);
    gl.Uniform1i(gl.GetUniformLocation(scene_effect_program,"mode"),mode);
    gl.Uniform1i(gl.GetUniformLocation(scene_effect_program,"constant_color"),int(color));
    gl.Uniform2f(gl.GetUniformLocation(scene_effect_program,"origin"),x,y);
    gl.Uniform2f(gl.GetUniformLocation(scene_effect_program,"extent"),w,h);
    gl.Uniform2f(gl.GetUniformLocation(scene_effect_program,"view"),float(scene_w),float(scene_h));
    gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);
    ok=gl.GetError()==GL_NO_ERROR;
  }
  gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D,0);
  gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D,0);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  return ok;
}

 
// R7 adapter: all coordinates are resolved top-left scene pixels.
namespace {
bool ui_region(int x, int y, int w, int h)
{
  return scene_fbo && x>=0 && y>=0 && w>0 && h>0 &&
         x<=scene_w && y<=scene_h && w<=scene_w-x && h<=scene_h-y;
}
int ui_mask_draw(unsigned texture, float x, float y, float w, float h,
                 unsigned ink, int cx, int cy, int cw, int ch)
{
  if (!scene_active || !texture || ink>255 || !ui_region(cx,cy,cw,ch)) return 0;
  gl.Enable(GL_SCISSOR_TEST);
  gl.Scissor(cx,scene_h-cy-ch,cw,ch);
  int ok=vd_gl_scene_effect(texture,x,y,w,h,1,ink,nullptr,0);
  gl.Disable(GL_SCISSOR_TEST);
  return ok;
}
}

int vd_gl_ui_glyph(int family, unsigned code, const unsigned char* mask,
                   float x, float y, float w, float h, unsigned ink,
                   int cx, int cy, int cw, int ch)
{
  if (!scene_active || family<0 || family>1 || code>255 || !mask) return 0;
  auto& glyph=ui_glyphs[family][code];
  if (glyph.texture && memcmp(glyph.coverage,mask,64)!=0) {
    vd_gl_sprite_free(glyph.texture);
    glyph.texture=0;
  }
  if (!glyph.texture) {
    unsigned char rg[128];
    for (int i=0;i<64;++i) { rg[2*i]=0; rg[2*i+1]=mask[i]?1:0; }
    glyph.texture=vd_gl_sprite_create(8,8,rg);
    if (!glyph.texture) return 0;
    memcpy(glyph.coverage,mask,64);
  }
  return ui_mask_draw(glyph.texture,x,y,w,h,ink,cx,cy,cw,ch);
}

int vd_gl_ui_rect(float x, float y, float w, float h, unsigned ink,
                  int cx, int cy, int cw, int ch)
{
  if (!scene_active) return 0;
  if (!ui_solid) {
    const unsigned char rg[]={0,1};
    ui_solid=vd_gl_sprite_create(1,1,rg);
  }
  return ui_mask_draw(ui_solid,x,y,w,h,ink,cx,cy,cw,ch);
}

int vd_gl_ui_upload(int x,int y,int w,int h,const unsigned char* pixels,int stride)
{
  if (!scene_active || !ui_region(x,y,w,h) || !pixels || stride<w ||
      size_t(h)>std::numeric_limits<size_t>::max()/size_t(stride)) return 0;
  // One explicit dirty-region transfer. Reverse CPU top-left rows for the FBO.
  std::vector<unsigned char> packed(size_t(w)*size_t(h));
  for (int row=0;row<h;++row)
    memcpy(packed.data()+size_t(h-1-row)*w,pixels+size_t(row)*stride,w);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D,scene_image);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT,1);
  gl.TexSubImage2D(GL_TEXTURE_2D,0,x,scene_h-y-h,w,h,GL_RED_INTEGER,
                   GL_UNSIGNED_BYTE,packed.data());
  gl.BindTexture(GL_TEXTURE_2D,image);
  return gl.GetError()==GL_NO_ERROR;
}

int vd_gl_ui_capture(int x,int y,int w,int h,unsigned char* pixels,int stride)
{
  if (!context || !ui_region(x,y,w,h) || !pixels || stride<w ||
      size_t(h)>std::numeric_limits<size_t>::max()/size_t(stride) ||
      size_t(w)>std::numeric_limits<size_t>::max()/4/sizeof(GLuint)) return 0;
  // Explicit screenshot only. RGBA_INTEGER/UNSIGNED_INT is the portable
  // unsigned integer attachment read format on ES3/WebGL2.
  std::vector<GLuint> row(size_t(w)*4);
  gl.BindFramebuffer(GL_FRAMEBUFFER,scene_fbo);
  gl.PixelStorei(GL_PACK_ALIGNMENT,1);
  bool ok=true;
  for (int i=0;i<h && ok;++i) {
    gl.ReadPixels(x,scene_h-y-1-i,w,1,GL_RGBA_INTEGER,GL_UNSIGNED_INT,row.data());
    ok=gl.GetError()==GL_NO_ERROR;
    if (ok) for (int j=0;j<w;++j) pixels[size_t(i)*stride+j]=static_cast<unsigned char>(row[4*size_t(j)]);
  }
  if (!scene_active) gl.BindFramebuffer(GL_FRAMEBUFFER,0);
  return ok;
}
