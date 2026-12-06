#include "1sp_hdrs.h"
#include "1sp_render.h"
#include "1sp_gpu_geometry.h"
#include "1sp_exact_math.h"
#include <1ba.h>
#include <1rg.h>

//----- komunikaty -----------------------------------------------------------

static char F_invtype[] = "invalid screen type %d, unable to %s";
static char F_invfunc[] = "invalid function flag 0x%08x, unable to %s";
static char F_nodef[]   = "unable to access sprite %s[%d%s] - %s data not loaded";

//----- stale i zmienne ------------------------------------------------------

unsigned char ccc_result[257];
extern "C" unsigned char *cc_result;
unsigned char *cc_result;

enum {UPsprite, UPshape, UPtool, UPshtool, UPshcopy, UPtr70, UPtr30, UPcoll, UPfade=11, UPshapeFade=12};

extern "C" void _uniput (int doit, intptr_t uses);
extern "C" void _uniput_scaled (int doit, intptr_t uses, int k, int rows);  // mods: scale

struct RLE
{
  int x,y,sx,sy,mirror,eos;
  unsigned char *def;
  int scr_sx,scr_sy,scr_llen;
  unsigned char *scr_adr;
};

extern "C" RLE rle;
RLE rle;

static char *mirror_name[4]={"","h","v","hv"};

static int put_functions []=  {UPsprite,UPtool,UPtr30,UPtr70};
static int shape_functions []={UPshape,UPshtool,-1,-1,UPshcopy};

static inline int maxv (int a, int b) { return ((a)>(b))?(a):(b); }
static inline int minv (int a, int b) { return ((a)<(b))?(a):(b); }

//----- uniwersalny put sprite -----------------------------------------------

inline void uniput (Screen &scr, int doit, intptr_t uses, int x, int y, Sprite &s, int p, int m, const Screen* shadow_source=nullptr,unsigned opacity=255)
{
  Phase &phase=s[p];
  Phase::Type *t=NULL;
  switch(scr.type)
  {
  case Spr::collis:
    if (!phase.collis.def[m&1])
      FAILURE (F_nodef,s.name,p,mirror_name[m&3],"collis");
    t=&phase.collis;
    break;
  case Spr::lores:
    if (!phase.lores.def[m&1])
      FAILURE (F_nodef,s.name,p,mirror_name[m&3],"lores");
    t=&phase.lores;
    break;
  case Spr::hires:
    if (!phase.hires.def[m&1])
      FAILURE (F_nodef,s.name,p,mirror_name[m&3],"hires");
    t=&phase.hires;
    break;
  }

  // Mods: scale. On a scaled hires screen each sprite pixel is a k*k block.
  int k=(scr.type==Spr::hires) ?Screen::k :1;
  rle.x=t->real_l*k+scr.convert(x)+scr.real_ox;
  rle.y=t->real_u*k+scr.convert(y)+scr.real_oy;
  rle.sx=(t->real_r-t->real_l)*k;
  rle.sy=(t->real_d-t->real_u)*k;
  rle.def=t->def[m&1];

  rle.mirror=m;
  if(Video::upside_down)
  {
    rle.y=scr.real_sy-rle.y-rle.sy;
    rle.mirror^=Spr::vmirror;
  }

  // Exact positions are used only by the bound scene target. Preserve
  // the integer legacy walker and do not cull scene sprites using its edges.
  const bool exact=scr.type==Spr::hires && doit!=UPcoll &&
    (doit!=UPshcopy || shadow_source) &&
    scr.fine_on && scr.fine_exact && scr.ox==scr.fine_refx &&
    scr.oy==scr.fine_refy && ff_render::ScopedRenderTarget::sceneOwns(scr.render_view());
  int64_t x16=0,y16=0;
  if(exact) {
    x16=ff_render::exact_picture_origin(rle.x,scr.fine_x,scr.fine_x16);
    y16=ff_render::exact_picture_origin(rle.y,scr.fine_y,scr.fine_y16,Video::upside_down!=0);
    if(!ff_gpu::sprite_intersects_picture(x16,y16,rle.sx,rle.sy,
                                          scr.real_sx,scr.real_sy)) return;
  }
  rle.eos=0;

  if(!exact) {
  if (rle.x>=scr.real_sx) return;
  if (rle.x>=0) rle.eos++;
  if (rle.y>=scr.real_sy) return;
  if (rle.y>=0) rle.eos++;

  if (rle.x+rle.sx<=scr.real_sx) rle.eos++;
  if (rle.x+rle.sx<=0) return;
  if (rle.y+rle.sy<=scr.real_sy) rle.eos++;
  if (rle.y+rle.sy<=0) return;
  }

  rle.scr_sx=scr.real_sx;
  rle.scr_sy=scr.real_sy;
  if((rle.scr_sx|rle.scr_sy)==0) return;

  rle.scr_llen=scr.real_llen;
  rle.scr_adr=nullptr; // borrow only in the immediate legacy walker below

  // Typed shadows use root-relative byte offsets; legacy pointer callers
  // remain on the immediate CPU walker until migrated.
  const bool typed_shadow=doit==UPshcopy && shadow_source &&
    ff_render::ScopedRenderTarget::gpuOwns(scr.render_view());
  if(doit!=UPcoll && (doit!=UPshcopy || typed_shadow) && scr.type!=Spr::collis)
  {
    ff_render::Command c(ff_render::Operation::sprite,scr.render_view());
    c.area={rle.x,rle.y,rle.sx,rle.sy};
    if(exact) {
      c.exactOrigin=true;
      c.exactX16=x16; c.exactY16=y16;
      if(scr.ground_lock && !Video::upside_down) c.groundLock=std::pair{scr.ground_x16,scr.ground_y16};
    }
    c.mode=doit; c.mirror=rle.mirror; c.scale=k; c.rows=t->real_d-t->real_u;
    c.asset=s.render_asset(); c.revision=s.render_revision();
    c.phase=p; c.artworkType=scr.type; c.definitionMirror=m&1;
    if(typed_shadow) {
      const auto& dst=scr.render_view();
      const auto& src=shadow_source->render_view();
      src.validate(); dst.validate();
      if(!src.aliases(dst))
        throw std::logic_error("shadow source must alias GPU root");
      c.source=ff_render::SurfaceView(dst.storage);
      c.legacyShadow=true;
      c.legacyShadowDx=int64_t(src.rect.x)-dst.rect.x;
      c.legacyShadowDy=int64_t(src.rect.y)-dst.rect.y;
    }
    const auto extent=s.definition_extent(scr.type,rle.def);
    size_t n=0;
    // Capture exact definition, including terminator. Bounds are allocation-relative.
    while(n+2<=extent) {
      unsigned len=unsigned(rle.def[n])|(unsigned(rle.def[n+1])<<8);
      n+=2;
      if(len==0xffff) {
        c.definition.assign(rle.def,rle.def+n); break;
      }
      if(len>=0x8000 || len>extent-n) break;
      n+=len;
    }
    if(c.definition.empty()) FAILURE("invalid render definition extent");
    if(doit==UPshape) c.color=*reinterpret_cast<const unsigned char*>(uses);
    if(doit==UPfade) { c.color=static_cast<uint8_t>(uses); c.lutResource=tsp.render_lut(); }
    if(doit==UPshapeFade) { c.color=static_cast<uint8_t>(opacity); c.lutResource=reinterpret_cast<const Tool*>(uses)->render_lut(); }
    if(doit==UPtool || doit==UPshtool || doit==UPtr70 || doit==UPtr30) {
      const bool large=doit==UPtr70 || doit==UPtr30;
      const bool gpu=ff_render::ScopedRenderTarget::gpuOwns(scr.render_view());
      if(large) {
        const auto& table=*reinterpret_cast<const Tsp*>(uses);
        if(gpu) c.lutResource=table.render_lut();
        else c.lut.assign(table.data(),table.data()+65536);
      } else {
        const auto& table=*reinterpret_cast<const Tool*>(uses);
        if(gpu) c.lutResource=table.render_lut();
        else c.lut.assign(table.data(),table.data()+256);
      }
    }
    ff_render::executeScreenCommand(c);
    return;
  }
  rle.scr_adr=doit==UPcoll ?const_cast<unsigned char*>(scr.cpu_read()) :scr.cpu_write();
  if(doit==UPshcopy && shadow_source)
    uses=reinterpret_cast<intptr_t>(shadow_source->cpu_read());
  else if(doit==UPtool || doit==UPshtool)
    uses=reinterpret_cast<intptr_t>(reinterpret_cast<const Tool*>(uses)->data());
  else if(doit==UPtr70 || doit==UPtr30)
    uses=reinterpret_cast<intptr_t>(reinterpret_cast<const Tsp*>(uses)->data());
  if(k>1)
  {
    if(doit==UPcoll)
      FAILURE("collision scan on a scaled screen");
    _uniput_scaled(doit,uses,k,t->real_d-t->real_u);  // mods: scale
  }
  else
    _uniput(doit,uses); // modyfikuje pola rle!
}

void Screen::put (int x, int y, Sprite &s, int p, int function, void *with)
{
  int m=function&Spr::mirror_mask;
  int f=function>>4;
  if((f<0 || size_t(f)>=sizeof(put_functions)/sizeof(put_functions[1]))||((f=put_functions[f])==-1))
    FAILURE(F_invfunc,function,"put sprite");
  uniput (*this, f, (intptr_t)with, x, y, s, p, m);
  if(debug_origins)
  {
    plot(Color::white,x,y);
    plot(Color::black,x+1,y);
    plot(Color::black,x-1,y);
    plot(Color::black,x,y+1);
    plot(Color::black,x,y-1);
  }
}

bool Screen::fade_available()
{
  return type==Spr::hires && ff_render::ScopedRenderTarget::sceneOwns(render_view()) &&
         Video::prepare_fade_palette();
}

void Screen::put_fade(int x,int y,Sprite& s,int p,unsigned opacity)
{
  if(!opacity) return;
  if(opacity>=255) { put(x,y,s,p); return; }
  if(fade_available()) uniput(*this,UPfade,intptr_t(opacity),x,y,s,p,0);
  else if(opacity>=213) put(x,y,s,p);
  else if(opacity>=128) put(x,y,s,p,Spr::with_tspsoft,&tsp);
  else if(opacity>=43) put(x,y,s,p,Spr::with_tsphard,&tsp);
}

void Screen::shape_fade(int x,int y,Sprite& s,int p,Tool& tool,unsigned opacity)
{
  if(!opacity) return;
  if(opacity>=255) { shape(x,y,s,p,Spr::with_tool,&tool); return; }
  if(fade_available()) uniput(*this,UPshapeFade,intptr_t(&tool),x,y,s,p,0,nullptr,opacity);
  else if(opacity>=128) shape(x,y,s,p,Spr::with_tool,&tool);
}

void Screen::shape (int x, int y, Sprite &s, int p, int function, void *with)
{
  int m=function&Spr::mirror_mask;
  int f=function>>4;
  if((f<0 || size_t(f)>=sizeof(shape_functions)/sizeof(shape_functions[1]))||((f=shape_functions[f])==-1))
    FAILURE(F_invfunc,function,"put sprite shape");
  uniput (*this, f, (intptr_t)with, x, y, s, p, m);
  if(debug_origins)
  {
    plot(Color::white,x,y);
    plot(Color::black,x+1,y);
    plot(Color::black,x-1,y);
    plot(Color::black,x,y+1);
    plot(Color::black,x,y-1);
  }
}

void Screen::shadow_copy(int x,int y,Sprite& s,int p,int mirror,const Screen& source)
{
  uniput(*this,UPshcopy,0,x,y,s,p,mirror&Spr::mirror_mask,&source);
}

unsigned char *Screen::check (int x, int y, Sprite &s, int p, int function, int mask)
{
  cc_result=ccc_result;
  *cc_result=0;

  int m=function&Spr::mirror_mask;
  uniput (*this, UPcoll, mask, x, y, s, p, m);

  return(ccc_result);
}

//----- operacje na ekranie --------------------------------------------------

void Screen::plot (int color, int x, int y)
{
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-real_oy-convert(1)) :(convert(y)+real_oy);
  if ((x<0)||(x>=real_sx)||(y<0)||(y>=real_sy))
    return;
  if ((type==Spr::hires)&&((x>real_sx-convert(1))||(y>real_sy-convert(1))))
    return;  // mods: smooth scrolling, an odd position (the 2x2 dot would pass the edge)
  if(ff_render::ScopedRenderTarget::gpuOwns(render_view())) {
    const int block=type==Spr::hires?convert(1):1;
    ff_render::Command c(ff_render::Operation::rectangle,render_view());
    c.area={x,y,block,block}; c.color=(unsigned char)color;
    ff_render::executeScreenCommand(c);
    return;
  }
  if((type==Spr::hires)&&(k>1))  // mods: scale, a 2k*2k dot
  {
    int b=convert(1);
    for (int i=0; i<b; i++)
      memset(cpu_write()+(y+i)*real_llen+x,color,b);
    return;
  }
  if(type==Spr::hires)
  {
    short c=(short)(color|color<<8);
    unsigned char *dst=cpu_write()+y*real_llen+x;
    *(short*)(dst)=c;
    *(short*)(dst+real_llen)=c;
  }
  else
    cpu_write()[y*real_llen+x]=(unsigned char)color;
}

void Screen::plot_weather(int color,int x,int y,int width,int height,int ex,int ey)
{
  if(!ex && !ey) {
    plot(color,x,y);
    return;
  }
  ff_render::weather_repeats(x,width,-ex,width+ex,[&](double px) {
    if(!ey) plot(color,int(px),y);
    else ff_render::weather_repeats(y,height,-ey,height+ey,
      [&](double py) { plot(color,int(px),int(py)); });
  });
}

void Screen::plot_weather_exact(int color,int current_x,int current_y,int vx,int vy,
                                double alpha,double camera_dx,double camera_dy,
                                int width,int height,int ex,int ey,int block)
{
  const double x=ff_render::weather_predict_anchor(current_x,vx,alpha,camera_dx,width);
  const double y=ff_render::weather_predict_anchor(current_y,vy,alpha,camera_dy,height);
  ff_render::weather_dot_repeats(x,width,ex,block,[&](int64_t px) {
    ff_render::weather_dot_repeats(y,height,ey,block,[&](int64_t py) {
      ff_render::Command c(ff_render::Operation::rectangle,render_view());
      c.area={0,0,block,block};
      c.exactOrigin=true;
      c.exactX16=int64_t(real_ox)*65536+px;
      c.exactY16=Video::upside_down?
        int64_t(real_sy-real_oy-block)*65536-py:
        int64_t(real_oy)*65536+py;
      c.color=(unsigned char)color;
      ff_render::executeScreenCommand(c);
    });
  });
}

void Screen::plot_sampled(Tool &tool,int x,int y,unsigned opacity)
{
  if(!opacity) return;
  if(opacity<255 && !fade_available()) { if(opacity<128) return; opacity=255; }
  // Preserve the original check/plot pair for CPU surfaces.
  if(!ff_render::ScopedRenderTarget::gpuOwns(render_view())) {
    plot(tool[check(x,y)],x,y);
    return;
  }
  const int block=type==Spr::hires?convert(1):1;
  const int px=convert(x)+real_ox;
  const int py=Video::upside_down?real_sy-convert(y)-real_oy-block:convert(y)+real_oy;
  if(px<0 || py<0 || px>real_sx-block || py>real_sy-block) return;
  // check() samples the bottom row of the logical dot when upside down.
  const int sy=Video::upside_down?py+block-1:py;
  ff_render::Command c(ff_render::Operation::sampledEffect,render_view());
  c.area={px,py,block,block}; c.sourceArea={px,sy,1,1};
  if(opacity<255) { c.mode=12; c.color=static_cast<uint8_t>(opacity); }
  c.lutResource=tool.render_lut();
  ff_render::executeScreenCommand(c);
}

void Screen::plotnc (int color, int x, int y)
{
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-real_oy-convert(1)) :(convert(y)+real_oy);
  DBG_CHECK((x>=0)&&(x<real_sx)&&(y>=0)||(y<real_sy));

  if(ff_render::ScopedRenderTarget::gpuOwns(render_view())) {
    const int block=type==Spr::hires?convert(1):1;
    ff_render::Command c(ff_render::Operation::rectangle,render_view());
    c.area={x,y,block,block}; c.color=(unsigned char)color;
    ff_render::executeScreenCommand(c);
    return;
  }
  if((type==Spr::hires)&&(k>1))  // mods: scale, a 2k*2k dot
  {
    int b=convert(1);
    for (int i=0; i<b; i++)
      memset(cpu_write()+(y+i)*real_llen+x,color,b);
    return;
  }
  if(type==Spr::hires)
  {
    short c=(short)(color|color<<8);
    unsigned char *dst=cpu_write()+y*real_llen+x;
    *(short*)(dst)=c;
    *(short*)(dst+real_llen)=c;
  }
  else
    cpu_write()[y*real_llen+x]=(unsigned char)color;
}

int Screen::check (int x, int y, int mask)
{
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-real_oy-1) :(convert(y)+real_oy);
  if ((x<0)||(x>=real_sx)||(y<0)||(y>=real_sy))
    return(0);
  return(cpu_read()[y*real_llen+x]&mask);
}

int Screen::checknc (int x, int y, int mask)
{
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-real_oy-1) :(convert(y)+real_oy);
  DBG_CHECK((x>=0)&&(x<real_sx)&&(y>=0)||(y<real_sy));

  return(cpu_read()[y*real_llen+x]&mask);
}

void Screen::rectangle (int color,int x,int y,int w,int h)
{
  w=convert(w);
  h=convert(h);
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-h-real_oy) :(convert(y)+real_oy);

  if(x<0)
  {
    w+=x;
    x=0;
  }
  if(y<0)
  {
    h+=y;
    y=0;
  }
  w=minv(real_sx-x,w);
  h=minv(real_sy-y,h);
  if ((w <= 0) || (h <= 0)) return;

  DBG_CHECK((x>=0)&&(y>=0)&&((x+w)<=real_sx)&&((y+h)<=real_sy));

  ff_render::Command c(ff_render::Operation::rectangle,render_view());
  c.area={x,y,w,h}; c.color=(unsigned char)color;
  ff_render::executeScreenCommand(c);
}

extern "C" void _fast_xlat (unsigned char *dst,unsigned char *tool,int len);

void Screen::rectangle (Tool &t,int x,int y,int w,int h)
{
  w=convert(w);
  h=convert(h);
  x=convert(x)+real_ox;
  y=Video::upside_down ?(real_sy-convert(y)-h-real_oy) :(convert(y)+real_oy);

  if(x<0)
  {
    w+=x;
    x=0;
  }
  if(y<0)
  {
    h+=y;
    y=0;
  }
  w=minv(real_sx-x,w);
  h=minv(real_sy-y,h);
  if ((w <= 0) || (h <= 0)) return;

  DBG_CHECK((x>=0)&&(y>=0)&&((x+w)<=real_sx)&&((y+h)<=real_sy));

  ff_render::Command c(ff_render::Operation::effect,render_view());
  c.area={x,y,w,h};
  if(ff_render::ScopedRenderTarget::gpuOwns(render_view())) c.lutResource=t.render_lut();
  else c.lut.assign(t.data(),t.data()+256);
  ff_render::executeScreenCommand(c);
}

void Screen::copy (Screen &scr, int x, int y, bool cache_source)
{
  x=scr.convert(x)+scr.real_ox;
  int l=maxv(0,x);
  int w=minv(real_sx,scr.real_sx-x);
  if(l>x) w-=(l-x);

  y=Video::upside_down ?(scr.real_sy-scr.convert(y)-scr.real_oy-real_sy) :scr.convert(y)+scr.real_oy;
  int u=maxv(0,y);
  int h=minv(real_sy,scr.real_sy-y);
  if(u>y) h-=(u-y);

  if ((w <= 0) || (h <= 0)) return;

  ff_render::Command c(ff_render::Operation::copy,scr.render_view());
  c.source=render_view(); c.sourceArea={l-x,u-y,w,h}; c.area={l,u,w,h};
  c.copyOrder=ff_render::CopyOrder::legacyRows;
  c.cacheCopySource=cache_source;
  ff_render::executeScreenCommand(c);
}

void Screen::copy (int transparent, Screen &scr, int x, int y)
{
  x=scr.convert(x)+scr.real_ox;
  int l=maxv(0,x);
  int w=minv(real_sx,scr.real_sx-x);
  if(l>x) w-=(l-x);

  y=Video::upside_down ?(scr.real_sy-scr.convert(y)-scr.real_oy-real_sy) :scr.convert(y)+scr.real_oy;
  int u=maxv(0,y);
  int h=minv(real_sy,scr.real_sy-y);
  if(u>y) h-=(u-y);

  if ((w <= 0) || (h <= 0)) return;

  ff_render::Command c(ff_render::Operation::copy,scr.render_view());
  c.source=render_view(); c.sourceArea={l-x,u-y,w,h}; c.area={l,u,w,h};
  c.copyOrder=ff_render::CopyOrder::legacyRows; c.transparent=transparent; c.keyedCopy=true;
  ff_render::executeScreenCommand(c);
}

void Screen::cls (int screen_color)
{
  if(screen_color==-1)
    screen_color=Color::black;
  ff_render::Command c(ff_render::Operation::clear,render_view());
  c.color=(unsigned char)screen_color;
  ff_render::executeScreenCommand(c);
  crsx=crsy=0;
}

//----- wlasciwosci ekranu ---------------------------------------------------

int Screen::mem_required (int _llen, int _sy, int t)
{
  DBG_CHECK((t==Spr::hires)||(t==Spr::lores)||(t==Spr::collis));
  return(convert(_llen,t)*convert(_sy,t));
}

void Screen::origin (int _ox,int _oy)
{
  ox=_ox; oy=_oy;
  real_ox=convert(ox+base_ox);  // mods: was convert(ox)
  real_oy=convert(oy);
  if (fine_on&&(ox==fine_refx)&&(oy==fine_refy))  // mods: smooth scrolling
  {
    real_ox+=fine_x;
    real_oy+=fine_y;
  }
}

// Mods: smooth scrolling. Shifts what is drawn at the origin (refx, refy) by (fx, fy) real
// pixels, also after the origin was changed and set back; other origins aren't shifted.
void Screen::set_fine (int refx, int refy, int fx, int fy)
{
  fine_on=1;
  fine_exact=false;
  ground_lock=false;
  fine_refx=refx;
  fine_refy=refy;
  fine_x=fx;
  fine_y=fy;
  origin(ox,oy);
}

void Screen::set_fine_wrapped(int refx,int refy,int fx,int fy,long long dx,long long dy,
                              int& x,int& y,int xsize,int ysize,int (*pixels_per_unit)())
{
  // Re-evaluate the periodic anchor using the exact residual so the
  // four wrapped draws cover the same domain across a fractional seam.
  x=ff_render::wrap_fixed_anchor(x,xsize,pixels_per_unit(),dx);
  y=ff_render::wrap_fixed_anchor(y,ysize,pixels_per_unit(),dy);
  set_fine16(refx,refy,fx,fy,dx,dy);
}

void Screen::prepare_plane_exact(long long x,long long y,int s,float mulx,float muly,
                                 const int *origin,long long& fx16,long long& fy16,
                                 long long& cam16x,long long& cam16y)
{
  // Keep the legacy gather origin, but retain the exact residual relative
  // to that origin. Quantize once to signed 16.16 picture pixels.
  fx16=ff_render::terrain_origin_fixed(x,s,mulx,origin[0]);
  fy16=ff_render::terrain_origin_fixed(y,s,muly,origin[1]);
  // Ground lock: the same exact camera the terrain origin was made from, in 16.16 picture px.
  cam16x=static_cast<long long>(ff_render::exact_plane_camera(x,s,mulx)*65536.0);
  cam16y=static_cast<long long>(ff_render::exact_plane_camera(y,s,muly)*65536.0);
}

int Screen::plane_camera_pixels(long long camera,int scale,float multiplier)
{
  return ff_render::plane_camera_pixels(camera,scale,multiplier);
}

void Screen::set_fine(int refx,int refy,int fx,int fy,int plane,
                      bool (*prepared_plane_exact)(int,long long&,long long&),
                      bool (*plane_camera16)(int,long long&,long long&))
{
  long long fx16,fy16;
  if(ff_render::ScopedRenderTarget::sceneOwns(render_view()) &&
     prepared_plane_exact(plane,fx16,fy16))
  {
    set_fine16(refx,refy,fx,fy,fx16,fy16);
    long long cx16,cy16;
    if(plane_camera16(plane,cx16,cy16)) set_ground_lock(cx16,cy16);
  }
  else set_fine(refx,refy,fx,fy);
}

void Screen::set_fine16(int refx,int refy,int fx,int fy,int64_t fx16,int64_t fy16)
{
  set_fine(refx,refy,fx,fy);
  fine_exact=true;
  fine_x16=fx16; fine_y16=fy16;
}

void Screen::clear_fine (void)
{
  fine_on=0;
  fine_exact=false;
  ground_lock=false;
  origin(ox,oy);
}

static void xinit (Screen *s, int _sx, int _sy, int _llen, int _type,
  Screen *os=NULL, int _x=0, int _y=0)
{
  if (_type==0)
    if(os==NULL)
      _type=Video::mode_flag;
    else
      _type=os->type;

  if ((_type!=Spr::hires)&&(_type!=Spr::lores)&&(_type!=Spr::collis))
    FAILURE (F_invtype,_type,"initialize screen");
  s->type=_type;

  s->sx=_sx;
  s->sy=_sy;
  if(os==NULL)
    s->llen=_llen;
  else
    s->llen=s->unconvert(_llen,os->type);

  s->real_sx=s->convert(s->sx);
  s->real_sy=s->convert(s->sy);
  s->real_llen=s->convert(s->llen);

  s->crsx=s->crsy=0;
  s->base_ox=0;  // mods
  s->fine_on=0;  // mods: smooth scrolling
  s->fine_exact=false;
  s->ground_lock=false;
  s->origin(0,0);

  if(os==NULL)
    s->onscreen=NULL;
  else
  {
    s->onx=_x;
    s->ony=_y;
    s->onscreen=os;
  }
  s->debug_origins=0;
}

void Screen::init (Screen &scr, int x, int y, int _sx, int _sy, int _type)
{
  xinit(this,_sx,_sy,scr.real_llen,_type,&scr,x,y);
  int py=Video::upside_down ?scr.real_sy-scr.convert(y)-real_sy :scr.convert(y);
  if(real_llen!=scr.real_llen) FAILURE("mixed stride screen view");
  surface_=scr.surface_.subview({scr.convert(x),py,real_sx,real_sy});
}

void Screen::init (unsigned char *_adr,int _sx, int _sy, int _llen, int _type)
{
  xinit(this,_sx,_sy,_llen,_type);
  if(!surface_.storage || !surface_.storage->wraps(_adr,real_sx,real_sy,real_llen))
    surface_=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(_adr,real_sx,real_sy,real_llen));
  else
    surface_=ff_render::SurfaceView(surface_.storage);
}

void Screen::init_visual(const ff_render::SurfaceView& view,int _sx,int _sy,int _type)
{
  view.validate();
  xinit(this,_sx,_sy,_sx,_type);
  if(type!=Spr::hires || view.storage->role()!=ff_render::Role::gpu ||
     view.rect.x || view.rect.y || view.rect.w!=real_sx || view.rect.h!=real_sy ||
     view.storage->stride()!=real_llen)
    throw std::logic_error("invalid visual screen layout");
  surface_=view;
}

void Screen::reinit (int _type)
{
  int _ox=ox, _oy=oy;
  if(onscreen) init(*onscreen,onx,ony,sx,sy,_type);
  else {
    auto old=surface_;
    xinit(this,sx,sy,llen,_type);
    if(real_llen!=old.storage->stride() || !ff_render::contains(old.rect,{0,0,real_sx,real_sy}))
      FAILURE("root reinit changes storage layout");
    surface_=old.subview({0,0,real_sx,real_sy});
  }
  origin(_ox,_oy);
}
