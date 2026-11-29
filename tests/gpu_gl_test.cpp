// Strict desktop GL integration test: no CPU fallback and no game assets required.
#include "1sp_gl.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_geometry.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <iostream>
#include <vector>
#include <cstring>
#include <cmath>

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
  pal[11]=0xffff00;
  pal[13]=0xff00ff;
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
    if (!vd_gl_scene_begin(11)) return 4;
    if (!vd_gl_scene_sprite(sprite,float(p.x),float(p.y),8,8) ||
        !vd_gl_scene_sprite(sprite,float(p.x)+4,0,8,8)) {
      vd_gl_scene_end(); return 5;
    }
    vd_gl_scene_end();
    std::vector<unsigned char> indices(std::size_t(w)*h);
    if (!vd_gl_scene_read_indices(indices.data(),w,h)) return 14;
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 6;
    std::vector<unsigned char> rgba(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    if (error()!=GL_NO_ERROR) return 7;
    // CPU oracle for ordered coverage, in top-left coordinates.
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned index=11;
      for (int layer=0;layer<2;++layer) {
        int sx=x-shift-layer*4;
        if (sx>=0 && sx<8 && y<8) {
          if (y<4) index=sx<4?0:7;
          else if (sx>=4) index=9;
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      unsigned rgb=(unsigned(rgba[i])<<16)|(unsigned(rgba[i+1])<<8)|rgba[i+2];
      if (indices[std::size_t(y)*w+x]!=index || rgb!=pal[index]) {
        std::cerr<<"pixel mismatch "<<x<<","<<y<<" shift "<<shift<<"\n";
        return 8;
      }
    }
  }
  // Non-commutative LUT exposes reversed source/destination indexing.
  unsigned char lut[65536];
  for (unsigned a=0;a<256;++a)
    for (unsigned b=0;b<256;++b)
      lut[a*256+b]=static_cast<unsigned char>((3*a+5*b)&255);
  unsigned char tool[256];
  for (unsigned i=0;i<256;++i) tool[i]=static_cast<unsigned char>(255-i);
  for (int mode : {1,2,3,5,6}) {
    // Use an injective grayscale palette to detect every index mismatch.
    for (unsigned i=0;i<256;++i) pal[i]=i*0x010101u;
    vd_gl_palette(pal);
    if (!vd_gl_scene_begin(13)) return 9;
    const auto* table=mode==1?nullptr:(mode<=3?tool:lut);
    unsigned size=mode==1?0:(mode<=3?256:65536);
    // Draw twice at the same position to verify destination ordering.
    for (int n=0;n<2;++n)
      if (!vd_gl_scene_effect(sprite,float(n*3),float(n*2),8,8,mode,11,table,size)) {
        vd_gl_scene_end(); return 10;
      }
    vd_gl_scene_end();
    std::vector<unsigned char> indices(std::size_t(w)*h);
    if (!vd_gl_scene_read_indices(indices.data(),w,h)) return 15;
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 11;
    std::vector<unsigned char> pixels(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if (error()!=GL_NO_ERROR) return 12;
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned d=13;
      for (int n=0;n<2;++n) {
        int sx=x-n*3, sy=y-n*2;
        if (sx>=0 && sy>=0 && sx<8 && sy<8 && (sy<4 || sx>=4)) {
          unsigned src=sy>=4?9:(sx<4?0:7);
          if (mode==1) d=11;
          else if (mode==2) d=tool[src];
          else if (mode==3) d=tool[d];
          else if (mode==5) d=lut[src*256+d];
          else d=lut[d*256+src];
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      if (indices[std::size_t(y)*w+x]!=d || pixels[i]!=d || pixels[i+1]!=d || pixels[i+2]!=d) {
        std::cerr<<"effect mismatch mode "<<mode<<" at "<<x<<","<<y<<"\n";
        return 13;
      }
    }
  }
  // Odd-width target catches pack-alignment mistakes. Fractional origins avoid
  // exact half-pixel ties; negative origin clips the left and top edges.
  const int fw=17, fh=19;
  if (!vd_gl_scene_resize(fw,fh) || !vd_gl_scene_begin(231)) return 16;
  const unsigned char mirrored[]={9,0,9,1,0,1,7,1};
  unsigned flipped=vd_gl_sprite_create(2,2,mirrored);
  if (!flipped) { vd_gl_scene_end(); return 17; }
  bool drawn=vd_gl_scene_sprite(sprite,-1.75f,-0.75f,7,9) &&
             vd_gl_scene_sprite(flipped,2.25f,3.25f,7,9);
  vd_gl_scene_end();
  vd_gl_sprite_free(flipped);
  std::vector<unsigned char> raw(fw*fh);
  if (!drawn || !vd_gl_scene_read_indices(raw.data(),fw,fh)) return 18;
  for (int y=0;y<fh;++y) for (int x=0;x<fw;++x) {
    unsigned expected=231;
    for (int n=0;n<2;++n) {
      float u=(x+0.5f-(n?2.25f:-1.75f))/7;
      float v=(y+0.5f-(n?3.25f:-0.75f))/9;
      if (u<0 || v<0 || u>=1 || v>=1) continue;
      int sx=int(u*2), sy=int(v*2);
      if (n) sy=1-sy;
      if (sy==0) expected=sx?7:0;
      else if (sx) expected=9;
    }
    if (raw[y*fw+x]!=expected) {
      std::cerr<<"fractional/clip/mirror mismatch "<<x<<","<<y<<"\n";
      return 19;
    }
  }
  return 0;
}
int main(int argc, char** argv)
{
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO)!=0) { std::cerr<<SDL_GetError()<<"\n"; return 1; }
  vd_gl_attributes();
  const bool es=argc==2 && std::strcmp(argv[1],"--gles")==0;
  if (es) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,0);
  }
  SDL_Window* window=SDL_CreateWindow("GPU integration",SDL_WINDOWPOS_UNDEFINED,
      SDL_WINDOWPOS_UNDEFINED,64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
  const char* reason=nullptr;
  int result=1;
  if (window && vd_gl_init(window,&reason)) {
    std::cout<<vd_gl_info()<<"\n";
    const bool actual_es=std::strstr(vd_gl_info(),"OpenGL ES")!=nullptr;
    result=actual_es==es ? run(window) : 20;
    if (result) std::cerr<<vd_gl_scene_error()<<"\n";
    vd_gl_quit();
  } else std::cerr<<(reason?reason:SDL_GetError())<<"\n";
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  if (result) std::cerr<<"GPU integration failed: "<<result<<"\n";
  return result;
}
