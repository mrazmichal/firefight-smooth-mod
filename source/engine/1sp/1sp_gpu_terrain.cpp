// R6 diagnostic: CPU gameplay remains authoritative; render terrain/background to a separate target.
#include "1sp_gpu_terrain.h"
#include "1sp_gl.h"
#include "1sp_gpu_rle.h"
#include "1sp_gpu_terrain_math.h"
#include <SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
namespace {
struct Tile {
  const unsigned char* base;
  const unsigned char* def;
  int w,h,flip;
  unsigned texture;
  size_t bytes;
};
std::vector<Tile> tiles;
constexpr size_t budget=64u*1024u*1024u;
size_t used=0,uploaded=0,draws=0,frames=0;
bool active=false,scoped=false,ready=false,failed=false;
double rx=0,ry=0,sx=1,sy=1;
int scene_width=0,scene_height=0,preview_mode=0;
unsigned texture(const unsigned char* base,size_t size,const unsigned char* def,int w,int h,int flip)
{
  for(const auto& t:tiles)
    if(t.base==base && t.def==def && t.w==w && t.h==h && t.flip==flip)
      return t.texture;
  auto b=reinterpret_cast<uintptr_t>(base),d=reinterpret_cast<uintptr_t>(def);
  if(!base || !def || d<b || d-b>=size || w<=0 || h<=0) return 0;
  ff_gpu::IndexedSprite decoded;
  if(!ff_gpu::decode_sprite(def,size-size_t(d-b),size_t(w),size_t(h),(budget-used)/2,decoded)) return 0;
  if(flip)
    for(int y=0;y<h/2;++y)
      for(size_t x=0;x<size_t(w)*2;++x)
        std::swap(decoded.pixels[size_t(y)*w*2+x],decoded.pixels[size_t(h-1-y)*w*2+x]);
  tiles.push_back({base,def,w,h,flip,0,decoded.pixels.size()});
  unsigned id=vd_gl_sprite_create(w,h,decoded.pixels.data());
  if(!id) { tiles.pop_back(); return 0; }
  tiles.back().texture=id;
  used+=decoded.pixels.size(); uploaded+=decoded.pixels.size();
  return id;
}
}
void gpu_terrain_begin(int mode,int w,int h,unsigned color)
{
  gpu_terrain_end(); ready=false;
  if(!mode || w<=0 || h<=0 || !SDL_GL_GetCurrentContext()) return;
  int dw=w,dh=h;
  if(mode==2) {
    SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(),&dw,&dh);
    if(dw<=0 || dh<=0) return;
    double scale=std::min(double(dw)/w,double(dh)/h);
    dw=std::max(1,int(w*scale)); dh=std::max(1,int(h*scale));
  }
  preview_mode=mode;
  scene_width=w; scene_height=h;
  sx=double(dw)/w; sy=double(dh)/h;
  failed=false;
  active=vd_gl_scene_resize(dw,dh) && vd_gl_scene_begin(color);
}
void gpu_terrain_scope(int enabled,double x,double y)
{
  scoped=enabled!=0; rx=x; ry=y;
}
void gpu_terrain_background(double x,double y,int s,int fx,int fy,int margin)
{
  if (!active || !scoped || preview_mode!=2) return;
  rx=ff_gpu::background_residual(x,s,fx,margin);
  ry=ff_gpu::background_residual(y,s,fy,margin);
}
void gpu_terrain_reset_residual() { rx=ry=0; }
void gpu_terrain_clear(unsigned color)
{
  if(!active || !scoped || failed) return;
  vd_gl_scene_end();
  active=vd_gl_scene_begin(color);
  if(!active) failed=true;
}
void gpu_terrain_sprite(const unsigned char* base,size_t size,const unsigned char* def,
  int w,int h,int flip,int x,int y,int k,int mode,const unsigned char* lut)
{
  if(!active || !scoped || failed || w<=0 || h<=0) return;
  double px=x+rx,py=y+ry,ww=double(w)*k,hh=double(h)*k;
  if(px+ww<=0 || py+hh<=0 || px>=scene_width || py>=scene_height) return;
  if(mode!=0 && mode!=1 && mode!=2 && mode!=3 && mode!=5 && mode!=6) { failed=true; return; }
  unsigned id=texture(base,size,def,w,h,flip);
  if(!id) { failed=true; return; }
  int ok=mode==0 ? vd_gl_scene_sprite(id,float(px*sx),float(py*sy),float(ww*sx),float(hh*sy))
    : vd_gl_scene_effect(id,float(px*sx),float(py*sy),float(ww*sx),float(hh*sy),
                         mode,mode==1 && lut?*lut:0,lut,mode==1?0u:mode<=3?256u:65536u);
  if(!ok) failed=true; else ++draws;
}
void gpu_terrain_end()
{
  if(active) { vd_gl_scene_end(); ready=!failed; }
  active=false; scoped=false;
}
void gpu_terrain_invalidate(const unsigned char* base)
{
  for(auto it=tiles.begin();it!=tiles.end();) {
    if(!base || it->base==base) {
      vd_gl_sprite_free(it->texture); used-=it->bytes; it=tiles.erase(it);
    } else ++it;
  }
}
void gpu_terrain_cancel()
{
  gpu_terrain_end(); ready=false; gpu_terrain_invalidate(nullptr);
}
bool gpu_terrain_present(const unsigned* palette,int out_w,int out_h,int x,int y,int w,int h)
{
  if(!ready) return false;
  ready=false;
  vd_gl_palette(palette);
  if(!vd_gl_scene_present(out_w,out_h,x,y,w,h)) return false;
  if(++frames%120==0 || frames==1)
    std::fprintf(stderr,"R6 terrain: frames=%zu draws=%zu uploaded_tile_bytes=%zu resident_tile_bytes=%zu\n",
      frames,draws,uploaded,used);
  return true;
}
