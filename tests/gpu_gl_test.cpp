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
      if (rgb!=pal[index]) {
        std::cerr<<"pixel mismatch "<<x<<","<<y<<" shift "<<shift<<"\n";
        return 8;
      }
    }
  }
  // Actual fractional raster origins at noninteger texel scale, using the
  // physical pixel-center oracle. A half-world-unit source texel is 3.5px.
  // A quarter texel moves 0.875px, crossing at least one pixel center.
  std::vector<unsigned char> previous;
  for (int frame=0;frame<4;++frame) {
    const int step=frame==0?0:1;
    const long long camera=frame==3?8192:0;
    const ff_gpu::ViewTransform view{camera,camera,7,7,2.2,3.1};
    const auto p=view.project(step*8192+camera,camera);
    if (!vd_gl_scene_begin(11)) return 14;
    if (!vd_gl_scene_sprite(sprite,float(p.x),float(p.y),7,7)) {
      vd_gl_scene_end(); return 15;
    }
    vd_gl_scene_end();
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 16;
    std::vector<unsigned char> rgba(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    if (error()!=GL_NO_ERROR) return 17;
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      const double sx=(x+0.5-p.x)/3.5, sy=(y+0.5-p.y)/3.5;
      unsigned index=11;
      if (sx>=0 && sx<2 && sy>=0 && sy<2) {
        if (sy<1) index=sx<1?0:7;
        else if (sx>=1) index=9;
      }
      const auto i=4*(std::size_t(h-1-y)*w+x);
      const unsigned rgb=(unsigned(rgba[i])<<16)|(unsigned(rgba[i+1])<<8)|rgba[i+2];
      if (rgb!=pal[index]) return 18;
    }
    if (frame==1 && rgba==previous) return 19;
    if (frame>=2 && rgba!=previous) return 20;
    previous=rgba;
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
      if (!vd_gl_scene_effect(sprite,0,0,8,8,mode,11,table,size)) {
        vd_gl_scene_end(); return 10;
      }
    vd_gl_scene_end();
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 11;
    std::vector<unsigned char> pixels(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if (error()!=GL_NO_ERROR) return 12;
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned d=13;
      if (x<8 && y<8 && (y<4 || x>=4)) {
        unsigned src=y>=4?9:(x<4?0:7);
        for (int n=0;n<2;++n) {
          if (mode==1) d=11;
          else if (mode==2) d=tool[src];
          else if (mode==3) d=tool[d];
          else if (mode==5) d=lut[src*256+d];
          else d=lut[d*256+src];
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      if (pixels[i]!=d || pixels[i+1]!=d || pixels[i+2]!=d) {
        std::cerr<<"effect mismatch mode "<<mode<<" at "<<x<<","<<y<<"\n";
        return 13;
      }
    }
  }
  // Allocate actual native-resolution integer render targets, without requiring
  // a correspondingly large desktop window. Read only a small indexed region.
  for (int nh : {1080,1440,2160}) {
    const int nw=nh*16/9;
    if (!vd_gl_scene_resize(nw,nh)) return 21;
    std::vector<unsigned char> last;
    for (int frame=0;frame<4;++frame) {
      const long long cam=frame==3?65536:0;
      const long long movement=frame==0?0:8192;
      auto view=ff_gpu::drawable_view(cam,cam,nw,nh,200.0*nw/nh,200);
      view.origin_x=16.17; view.origin_y=12.17;
      const auto p=view.project(cam+movement,cam);
      const double scale=view.pixels_per_unit_x*0.5;
      if (!vd_gl_scene_begin(11)) return 22;
      if (!vd_gl_scene_sprite(sprite,float(p.x),float(p.y),
                               float(2*scale),float(2*scale))) {
        vd_gl_scene_end(); return 23;
      }
      std::vector<unsigned char> raw(16*16);
      read(16,nh-28,16,16,GL_RED_INTEGER,GL_UNSIGNED_BYTE,raw.data());
      const auto err=error();
      vd_gl_scene_end();
      if (err!=GL_NO_ERROR) return 24;
      for (int y=12;y<28;++y) for (int x=16;x<32;++x) {
        const double sx=(x+0.5-p.x)/scale, sy=(y+0.5-p.y)/scale;
        unsigned expected=11;
        if (sx>=0 && sx<2 && sy>=0 && sy<2) {
          if (sy<1) expected=sx<1?0:7;
          else if (sx>=1) expected=9;
        }
        if (raw[(27-y)*16+x-16]!=expected) return 25;
      }
      if (frame==1 && raw==last) return 26;
      if (frame>=2 && raw!=last) return 27;
      last=raw;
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
