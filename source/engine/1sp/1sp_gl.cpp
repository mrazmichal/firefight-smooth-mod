// Mods: gl. See 1sp_gl.h. Every GL function comes from SDL_GL_GetProcAddress, so nothing links
// against a GL library on the desktop (Windows' opengl32.dll exports only GL 1.1 anyway).

#include "1sp_gl.h"
#include "1sp_subpixel_record.h"
#include "1sp_subpixel_shader.h"
#include <algorithm>
#include <vector>
#include <SDL.h>
#include <SDL_opengl.h>
#include <string.h>
#include <stdio.h>

#ifndef APIENTRY
#define APIENTRY
#endif

#define FF_GL_FUNCTIONS(X) \
  X(void, GetIntegerv, (GLenum, GLint*)) \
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
  X(void, Disable, (GLenum)) \
  X(void, DrawArrays, (GLenum, GLint, GLsizei))

namespace {

#define FF_GL_DECLARE(ret, name, args) ret (APIENTRY *name) args;
struct Gl { FF_GL_FUNCTIONS(FF_GL_DECLARE) } gl;
#undef FF_GL_DECLARE

SDL_GLContext context;
GLuint program, vao, image, palette;
GLint  u_size, u_sharp;
GLuint subpixel_program;
struct SubpixelTexture { GLuint id=0; int width=0,height=0; };
SubpixelTexture subpixel_textures[6];
GLint subpixel_size,subpixel_grid;
int subpixel_max_texture;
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


// Separate opt-in program. Failure never prevents the legacy renderer from starting.
bool init_subpixel()
{
  if (subpixel_program) return true;
  error_text[0]=0;
  GLuint vs=compile(GL_VERTEX_SHADER,vertex_src);
  if (!vs) return false;
  GLuint fs=compile(GL_FRAGMENT_SHADER,ff_subpixel_fragment);
  if (!fs) { gl.DeleteShader(vs); return false; }
  GLuint p=gl.CreateProgram();
  gl.AttachShader(p,vs); gl.AttachShader(p,fs); gl.LinkProgram(p);
  gl.DeleteShader(vs); gl.DeleteShader(fs);
  GLint ok=0; gl.GetProgramiv(p,GL_LINK_STATUS,&ok);
  if (!ok) {
    gl.GetProgramInfoLog(p,sizeof(error_text),NULL,error_text);
    gl.DeleteProgram(p); return false;
  }
  subpixel_program=p;
  gl.UseProgram(p);
  const char* names[]={"base_image","palette","commands","pixels","tables","bins","refs"};
  for (int i=0;i<7;++i) gl.Uniform1i(gl.GetUniformLocation(p,names[i]),i);
  subpixel_size=gl.GetUniformLocation(p,"size");
  subpixel_grid=gl.GetUniformLocation(p,"grid");
  gl.GetIntegerv(GL_MAX_TEXTURE_SIZE,&subpixel_max_texture);
  return gl.GetError()==GL_NO_ERROR;
}

void release_subpixel()
{
  for (auto& t:subpixel_textures) {
    if (t.id&&gl.DeleteTextures) gl.DeleteTextures(1,&t.id);
    t={};
  }
  if (subpixel_program&&gl.DeleteProgram) gl.DeleteProgram(subpixel_program);
  subpixel_program=0;
}

bool upload_subpixel(int slot,int unit,int w,int h,GLint internal,GLenum format,GLenum type,const void* data)
{
  if (w<=0||h<=0||w>subpixel_max_texture||h>subpixel_max_texture) return false;
  auto& t=subpixel_textures[slot];
  gl.ActiveTexture(GL_TEXTURE0+unit);
  if (!t.id) gl.GenTextures(1,&t.id);
  gl.BindTexture(GL_TEXTURE_2D,t.id);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  if (t.width!=w||t.height<h) {
    int capacity=h;
    while (capacity<subpixel_max_texture/2&&capacity<2*h) capacity*=2;
    gl.TexImage2D(GL_TEXTURE_2D,0,internal,w,capacity,0,format,type,NULL);
    t.width=w; t.height=capacity;
  }
  gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,format,type,data);
  return gl.GetError()==GL_NO_ERROR;
}

template<class T>
bool upload_packed(int slot,int unit,const T* data,std::size_t count,int components,
                   GLint internal,GLenum format,GLenum type)
{
  const int w=std::min(1024,subpixel_max_texture);
  if (w<=0||components<=0||count%components) return false;
  const auto texels=std::max<std::size_t>(1,count/components);
  const auto rows=(texels+w-1)/w;
  if (rows>static_cast<std::size_t>(subpixel_max_texture)) return false;
  static std::vector<T> padded;
  padded.resize(rows*w*components);
  if (count) std::copy(data,data+count,padded.begin());
  std::fill(padded.begin()+count,padded.end(),T{});
  return upload_subpixel(slot,unit,w,static_cast<int>(rows),internal,format,type,padded.data());
}

bool draw_subpixel()
{
  if (!ff_subpixel::ready()) return false;
  const auto& f=ff_subpixel::frame();
  if (f.width!=tex_w||f.height!=tex_h) return false;
  // Limit worst-case shader loops. An unusually dense frame falls back intact.
  for (std::size_t i=1;i<f.bins.size();i+=2) if (f.bins[i]>1024) {
    static bool warned=false;
    if (!warned) { fprintf(stderr,"subpixel: tile command budget exceeded; using legacy image\n"); warned=true; }
    return false;
  }
  bool ok=init_subpixel();
  if (ok) {
    gl.UseProgram(subpixel_program);
    gl.Uniform2f(subpixel_size,static_cast<float>(f.width),static_cast<float>(f.height));
    gl.Uniform1i(subpixel_grid,4);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D,palette);
    // Command is exactly four RGBA32I texels; upload as raw signed integers.
    // Copy object representations rather than type-punning across std::array members.
    static std::vector<std::int32_t> command_data;
    command_data.resize(f.commands.size()*16);
    if (!command_data.empty()) memcpy(command_data.data(),f.commands.data(),command_data.size()*sizeof(std::int32_t));
    ok=upload_subpixel(0,0,f.width,f.height,GL_R8,GL_RED,GL_UNSIGNED_BYTE,f.base.data())&&
       upload_packed(1,2,command_data.data(),command_data.size(),4,GL_RGBA32I,GL_RGBA_INTEGER,GL_INT)&&
       upload_packed(2,3,f.pixels.data(),f.pixels.size(),1,GL_R16UI,GL_RED_INTEGER,GL_UNSIGNED_SHORT)&&
       upload_packed(3,4,f.tables.data(),f.tables.size(),1,GL_R8UI,GL_RED_INTEGER,GL_UNSIGNED_BYTE)&&
       upload_subpixel(4,5,f.tiles_x,f.tiles_y,GL_RG32UI,GL_RG_INTEGER,GL_UNSIGNED_INT,f.bins.data())&&
       upload_packed(5,6,f.refs.data(),f.refs.size(),1,GL_R32UI,GL_RED_INTEGER,GL_UNSIGNED_INT);
    if (ok) {
      gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);
      ok=gl.GetError()==GL_NO_ERROR;
    }
  }
  gl.UseProgram(program);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
  if (ok) {
    static bool reported=false;
    if (!reported) { fprintf(stderr,"subpixel: ordered GPU composition active (4x sample grid)\n"); reported=true; }
  }
  if (!ok) {
    fprintf(stderr,"subpixel GL unavailable: %s\n",error_text[0]?error_text:"texture upload or draw failed");
    ff_subpixel::set_backend_available(false);
    release_subpixel();
  }
  return ok;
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
  ff_subpixel::set_backend_available(true);
  return 1;
}

void vd_gl_quit (void)
{
  ff_subpixel::set_backend_available(false);
  if (context)
  {
    release_subpixel();
    vd_gl_free_texture();
    if (gl.DeleteTextures && palette)
      gl.DeleteTextures(1, &palette);
    if (gl.DeleteVertexArrays && vao)
      gl.DeleteVertexArrays(1, &vao);
    if (gl.DeleteProgram && program)
      gl.DeleteProgram(program);
    SDL_GL_DeleteContext(context);
  }
  context = NULL;
  palette = vao = program = image = 0;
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

void vd_gl_upload (const unsigned char *buf, const unsigned *argb)
{
  if (!image)
    return;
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
  if (ff_subpixel::ready()) {
    const bool shown=draw_subpixel();
    ff_subpixel::note_presented(shown);
    if (shown) return;
  }
  gl.Uniform2f(u_size, (GLfloat)tex_w, (GLfloat)tex_h);
  gl.Uniform1i(u_sharp, sharp);
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void vd_gl_swap (SDL_Window *window)
{
  SDL_GL_SwapWindow(window);
}
