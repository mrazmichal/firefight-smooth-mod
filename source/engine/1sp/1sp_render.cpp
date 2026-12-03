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
