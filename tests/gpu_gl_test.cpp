// Strict desktop GL integration test: no CPU fallback and no game assets required.
#include "1sp_gl.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_geometry.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <iostream>
#include <vector>

#ifndef APIENTRY
#define APIENTRY
#endif

static int run(SDL_Window* window)
{
  using ReadPixels = void (APIENTRY *)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
  using GetError = GLenum (APIENTRY *)(void);
  auto read = reinterpret_cast<ReadPixels>(SDL_GL_GetProcAddress("glReadPixels"));
  auto error = reinterpret_cast<GetError>(SDL_GL_GetProcAddress("glGetError"));
  if (!read || !error) return 1;
  int w=0,h=0;
  vd_gl_drawable_size(window,&w,&h);
  if (w<16 || h<16 || !vd_gl_scene_resize(w,h)) return 2;
  unsigned pal[256]={};
  pal[0]=0xff0000; // covered zero must be red, not transparent
  pal[7]=0x00ff00;
  pal[9]=0x0000ff;
  vd_gl_palette(pal);
  // First row: two covered texels (0,7). Second row: skip one, then 9.
  const unsigned char data[]={
    8,0,1,0,0,0,2,0,0,7,
    7,0,1,0,1,0,1,0,9,
    255,255
  };
  ff_gpu::SpriteCache cache(1024,vd_gl_sprite_create,vd_gl_sprite_free);
  unsigned sprite=cache.get(1,1,data,sizeof(data),2,2);
  if (!sprite) return 3;
  // 4 drawable pixels per source texel. Quarter-texel world movement = 1 pixel.
  for (int shift=0;shift<2;++shift) {
    ff_gpu::ViewTransform view{0,0,4,4,0,0};
    auto p=view.project(shift*16384,0);
    if (!vd_gl_scene_begin(9)) return 4;
    if (!vd_gl_scene_sprite(sprite,float(p.x),float(p.y),8,8) ||
        !vd_gl_scene_sprite(sprite,float(p.x)+4,0,8,8)) {
      vd_gl_scene_end(); return 5;
    }
    vd_gl_scene_end();
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 6;
    std::vector<unsigned char> rgba(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    if (error()!=GL_NO_ERROR) return 7;
    // CPU oracle for ordered coverage, in top-left coordinates.
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned index=9;
      for (int layer=0;layer<2;++layer) {
        int sx=x-shift-layer*4;
        if (sx>=0 && sx<8 && y<8) {
          if (y<4) index=sx<4?0:7;
          else if (sx>=4) index=9;
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      unsigned rgb=(unsigned(rgba[i])<<16)|(unsigned(rgba[i+1])<<8)|rgba[i+2];
      if (rgb!=pal[index]) {
        std::cerr<<"pixel mismatch "<<x<<","<<y<<" shift "<<shift<<"\n";
        return 8;
      }
    }
  }
  return 0;
}
int main()
{
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO)!=0) { std::cerr<<SDL_GetError()<<"\n"; return 1; }
  vd_gl_attributes();
  SDL_Window* window=SDL_CreateWindow("GPU integration",SDL_WINDOWPOS_UNDEFINED,
      SDL_WINDOWPOS_UNDEFINED,64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
  const char* reason=nullptr;
  int result=1;
  if (window && vd_gl_init(window,&reason)) {
    result=run(window);
    vd_gl_quit();
  } else std::cerr<<(reason?reason:SDL_GetError())<<"\n";
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  if (result) std::cerr<<"GPU integration failed: "<<result<<"\n";
  return result;
}
