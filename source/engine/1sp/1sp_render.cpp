#include "1sp_hdrs.h"
#include "1sp_render.h"
#include "1sp_gl.h"

// Keep the exact walker ABI. The walker mutates this global; only the owning
// render thread may enter this adapter or the legacy collision path.
struct RLE {
  int x,y,sx,sy,mirror,eos;
  unsigned char *def;
  int scr_sx,scr_sy,scr_llen;
  unsigned char *scr_adr;
};
extern "C" RLE rle;
extern "C" void _uniput(int,intptr_t);
extern "C" void _uniput_scaled(int,intptr_t,int,int);

void ff_render::executeLegacySprite(const Command& c)
{
  const auto& d=c.destination;
  d.validate();
  if(c.coordinates!=Coordinates::parity || c.mode<0 || c.mode>6 || c.mode==4 ||
     c.scale<1 || c.rows<0 || c.definition.size()<2 ||
     c.clip.x!=0 || c.clip.y!=0 || c.clip.w!=d.rect.w || c.clip.h!=d.rect.h)
    throw std::logic_error("unsupported legacy sprite command");
  auto a=c.area;
  if(a.w<=0 || a.h<=0 || a.x>=d.rect.w || a.y>=d.rect.h ||
     int64_t(a.x)+a.w<=0 || int64_t(a.y)+a.h<=0) return;
  if((c.mode==2 || c.mode==3) && c.lut.size()!=256)
    throw std::logic_error("sprite LUT size");
  if((c.mode==5 || c.mode==6) && c.lut.size()!=65536)
    throw std::logic_error("sprite transparency LUT size");
  rle={a.x,a.y,a.w,a.h,c.mirror,0,const_cast<unsigned char*>(c.definition.data()),
       d.rect.w,d.rect.h,d.storage->stride(),d.cpuWrite()};
  rle.eos=(a.x>=0)+(a.y>=0)+(int64_t(a.x)+a.w<=d.rect.w)+(int64_t(a.y)+a.h<=d.rect.h);
  intptr_t uses=0;
  if(c.mode==1) uses=reinterpret_cast<intptr_t>(&c.color);
  else if(c.mode!=0) uses=reinterpret_cast<intptr_t>(c.lut.data());
  if(c.scale>1) _uniput_scaled(c.mode,uses,c.scale,c.rows);
  else _uniput(c.mode,uses);
  // Do not leave a dangling pointer to captured bytes.
  rle.def=nullptr; rle.scr_adr=nullptr;
}

// R3 integration checkpoint: CPU remains authoritative until the GPU command
// and optional independent legacy reference both complete. No collision reads
// or raw-pointer consumers see GPU-only bytes. This is deliberately NOT the
// final transfer-free renderer.
bool ff_render::tryGpuSprite(const Command& c, bool verify)
{
  if(ScopedRenderTarget::active()) return false;
  const auto& d=c.destination;
  d.validate();
  const auto a=c.area;
  const int w=d.rect.w,h=d.rect.h;
  if(c.op!=Operation::sprite || c.coordinates!=Coordinates::parity ||
     d.storage->role()!=Role::cpu || c.artworkType!=Spr::hires ||
     c.mode<0 || c.mode>6 || c.mode==4 || c.scale<1 || c.rows<1 ||
     a.w<=0 || a.h<=0 || a.w%c.scale || a.h%c.scale ||
     a.h/c.scale!=c.rows || c.phase<0 || c.definitionMirror<0 || c.definitionMirror>1 ||
     !c.asset || c.definition.empty() || w<=0 || h<=0 ||
     c.clip.x || c.clip.y || c.clip.w!=w || c.clip.h!=h) return false;
  if(c.lut.size()!=size_t(c.mode==2 || c.mode==3?256:c.mode==5 || c.mode==6?65536:0))
    return false;
  if(!vd_gl_scene_resize(w,h)) return false;
  const auto* src=d.cpuRead();
  const int stride=d.storage->stride();
  std::vector<uint8_t> seed(size_t(w)*h), actual(seed.size());
  for(int y=0;y<h;++y)
    std::memcpy(seed.data()+size_t(y)*w,src+size_t(y)*stride,w);
  // Same six-slot asset key convention as Sprite::convert invalidation.
  const uint64_t id=c.asset+uint64_t(c.phase)*6+uint64_t(c.definitionMirror);
  const unsigned texture=vd_gl_asset_texture(id,c.revision,c.definition.data(),
      c.definition.size(),a.w/c.scale,c.rows);
  if(!texture || !vd_gl_scene_seed(seed.data(),w,h) || !vd_gl_scene_begin_seeded()) return false;
  const bool flip=(c.mirror&Spr::vmirror)!=0;
  const bool drawn=vd_gl_scene_effect(texture,float(a.x),
      float(int64_t(a.y)+(flip?a.h:0)),float(a.w),flip?-float(a.h):float(a.h),
      c.mode,c.color,c.lut.empty()?nullptr:c.lut.data(),unsigned(c.lut.size()));
  vd_gl_scene_end();
  if(!drawn || !vd_gl_scene_read_indices(actual.data(),w,h)) return false;
  if(verify) {
    auto reference=std::make_shared<SurfaceStorage>(w,h,w);
    std::memcpy(reference->cpuWrite(),seed.data(),seed.size());
    Command oracle=c;
    oracle.destination=SurfaceView(reference);
    oracle.source=oracle.destination;
    executeLegacySprite(oracle);
    if(!std::equal(actual.begin(),actual.end(),reference->cpuRead())) return false;
  }
  auto* dst=d.cpuWrite();
  for(int y=0;y<h;++y)
    std::memcpy(dst+size_t(y)*stride,actual.data()+size_t(y)*w,w);
  return true;
}
