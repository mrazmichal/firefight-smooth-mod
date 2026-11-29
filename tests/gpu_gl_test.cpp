// Strict desktop GL integration test: no CPU fallback and no game assets required.
#include "1sp_gl.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_geometry.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <iostream>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <cstring>

// Same ABI as the legacy walker, linked from cwengine (not a reimplementation).
struct RLE {
  int x,y,sx,sy,mirror,eos;
  unsigned char* def;
  int scr_sx,scr_sy,scr_llen;
  unsigned char* scr_adr;
};
extern "C" { RLE rle; unsigned char* cc_result; }
extern "C" void _uniput(int,intptr_t);
extern "C" void _uniput_scaled(int,intptr_t,int,int);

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
  // Exhaustive input pairs, rendered into the integer target.
  if (!vd_gl_scene_resize(256,256)) return 14;
  std::vector<unsigned char> src(256*256*2), dst(src.size());
  for (int s=0;s<256;++s) for (int d=0;d<256;++d) {
    auto i=2*(s*256+d);
    src[i]=static_cast<unsigned char>(s); dst[i]=static_cast<unsigned char>(d);
    src[i+1]=dst[i+1]=1;
  }
  unsigned st=vd_gl_sprite_create(256,256,src.data()), dt=vd_gl_sprite_create(256,256,dst.data());
  if (!st || !dt) return 15;
  for (int mode : {0,1,2,3,5,6}) {
    if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(dt,0,0,256,256)) return 16;
    const auto* table=mode<=1?nullptr:(mode<=3?tool:lut);
    if (!vd_gl_scene_effect(st,0,0,256,256,mode,11,table,mode<=1?0:(mode<=3?256:65536))) return 17;
    std::vector<unsigned char> pixels(256*256);
    if (!vd_gl_scene_read_indices(pixels.data(),pixels.size())) return 19;
    vd_gl_scene_end();
    for (int s=0;s<256;++s) for (int d=0;d<256;++d) {
      unsigned expected=mode==0?s:mode==1?11:mode==2?tool[s]:mode==3?tool[d]:mode==5?lut[s*256+d]:lut[d*256+s];
      if (pixels[s*256+d]!=expected) return 20;
    }
  }
  vd_gl_sprite_free(st); vd_gl_sprite_free(dt);
  if (!vd_gl_scene_begin(0) || !vd_gl_scene_clear(11) ||
      !vd_gl_scene_plot(0,0,1,7,true) ||
      !vd_gl_scene_copy(0,0,1,0,4,1,0) ||
      !vd_gl_scene_rectangle(-1,1,3,1,9,nullptr) ||
      !vd_gl_scene_rectangle(0,1,1,1,0,tool) ||
      vd_gl_scene_copy(0,0,1,0,4,1) ||
      !vd_gl_scene_shcopy(sprite,0,4,2,2,0,0)) return 21;
  vd_gl_scene_end();
  if (!vd_gl_scene_present(256,256,0,0,256,256)) return 22;
  std::vector<unsigned char> out(256*256*4);
  read(0,0,256,256,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
  if (error()!=GL_NO_ERROR) return 23;
  for (int x=0;x<5;++x) if (out[4*(255*256+x)]!=7) return 24;
  if (out[4*(254*256)]!=tool[9] || out[4*(254*256+1)]!=9 ||
      out[4*(254*256+2)]!=11 || out[4*(251*256)]!=7) return 25;
  // Real legacy walker oracle: mixed literal/fill rows, both mirror
  // orders, signed offsets including row crossings, clipped and scaled.
  unsigned char definition[]={
    13,0,2,0,0,0,2,0,3,8,1,0,254,255,9,
    7,0,1,0,0,0,251,255,4,
    255,255
  };
  constexpr int root=16;
  if (!vd_gl_scene_resize(root,root)) return 26;
  std::vector<unsigned char> initial(root*root), covered(root*root*2), actual(root*root);
  for (int i=0;i<root*root;++i) {
    initial[i]=static_cast<unsigned char>(i);
    covered[2*i]=initial[i]; covered[2*i+1]=1;
  }
  unsigned background=vd_gl_sprite_create(root,root,covered.data());
  if (!background) return 27;
  for (int k : {1,2}) for (bool mirror : {false,true})
    for (int offset : {-17,-16,-1,1,16,17})
      for (int x : {-1,3}) {
        int y=3;
        // For clipped-left cases with negative offsets, source still stays
        // within root because y>=3. The legacy pointer arithmetic is valid.
        std::vector<unsigned char> backing(root*root+64);
        auto* base=backing.data()+32;
        std::copy(initial.begin(),initial.end(),base);
        rle={x,y,5*k,2*k,mirror?2:0,x>=0?4:3,definition,
             root,root,root,base};
        auto uses=reinterpret_cast<intptr_t>(base+offset);
        if (k==1) _uniput(4,uses);
        else _uniput_scaled(4,uses,k,2);
        if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(background,0,0,root,root) ||
            !vd_gl_scene_shcopy_rle(definition,sizeof(definition),5,2,x,y,k,mirror,
                                    0,0,root,root,offset) ||
            !vd_gl_scene_read_indices(actual.data(),actual.size())) return 28;
        vd_gl_scene_end();
        if (!std::equal(actual.begin(),actual.end(),base)) {
          std::cerr<<"shcopy mismatch k="<<k<<" mirror="<<mirror<<" offset="<<offset<<" x="<<x<<"\n";
          return 29;
        }
      }
  // Distinct immutable texture and keyed clipping, including zero indices.
  if (!vd_gl_scene_begin(99) ||
      !vd_gl_scene_copy_texture(background,root,root,0,0,-2,1,5,2,3) ||
      !vd_gl_scene_read_indices(actual.data(),actual.size())) return 30;
  vd_gl_scene_end();
  for (int yy=0;yy<root;++yy) for (int xx=0;xx<root;++xx) {
    unsigned char expected=99;
    if (yy>=1 && yy<3 && xx<3) {
      unsigned char s=initial[(yy-1)*root+xx+2];
      if (s!=3) expected=s;
    }
    if (actual[yy*root+xx]!=expected) return 31;
  }
  // Same-root copy reference follows Screen::copy's exact row/pixel order.
  for (int key : {-1,0,17}) for (int dx : {-2,0,1,5}) for (int dy : {-2,0,1,5}) {
    int sx=3,sy=3,x=3+dx,y=3+dy,w=5,h=4;
    if (key==-1 && dy==0 && dx!=0 && dx>-w && dx<w) continue;
    auto expected=initial;
    if (dx || dy) for (int j=0;j<h;++j) {
      if (key==-1) {
        std::memcpy(expected.data()+(y+j)*root+x,expected.data()+(sy+j)*root+sx,w);
      } else for (int i=0;i<w;++i) {
        unsigned char s=expected[(sy+j)*root+sx+i];
        if (s!=key) expected[(y+j)*root+x+i]=s;
      }
    }
    if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(background,0,0,root,root) ||
        !vd_gl_scene_copy(sx,sy,x,y,w,h,key) ||
        !vd_gl_scene_read_indices(actual.data(),actual.size())) return 32;
    vd_gl_scene_end();
    if (actual!=expected) return 33;
  }
  vd_gl_sprite_free(background);
  return 0;
}
int main()
{
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO)!=0) { std::cerr<<SDL_GetError()<<"\n"; return 1; }
  vd_gl_attributes();
  SDL_Window* window=SDL_CreateWindow("GPU integration",SDL_WINDOWPOS_UNDEFINED,
      SDL_WINDOWPOS_UNDEFINED,256,256,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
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
