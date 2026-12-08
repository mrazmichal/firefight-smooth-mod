#include "1sp_hdrs.h"
#include "1sp_vide.h"
#include "1sp_gl.h"
#include <algorithm>
#include <vector>
#include <compat/browser.h>
#include <1ba.h>
#include <1rg.h>

//----- komunikaty -----------------------------------------------------------

static char F_outrange[] = "can't access sprite %s[%d] - phase index out of range";
static char F_snotinit[] = "trying to access not initialized sprite";
static char F_cantcopy[] = "trying to clone not initialized sprite";

//----- czesc glowna sprajtow ------------------------------------------------

// Port: opens the SDL window (none when headless). The engine still identifies "its window" by
// Comm::hwnd, so this returns a placeholder handle.
HWND Spr::create_window (Spr::work_modes work_mode, HINSTANCE hinstance, char *class_name, char *window_name)
{
  (void)work_mode;
  (void)hinstance;
  (void)class_name;
  if(!Video::headless)
    VD_sdl::create_window(window_name);
  else
    Video_device::active=1;  // nothing is shown, but frames are still produced (and dumped)
  static char window;
  return((HWND)&window);
}

int Screen::convert_accelerator[5]={0,0,1,0,2};
int Screen::k=1;  // mods: scale
static int rot_tab[9]={0,0,1,0,2,0,0,0,3};

void Spr::init (Spr::work_modes work_mode, int use_320x200, int use_640x400)
{
  CHECK(Comm::hwnd!=NULL);
  
  DBG_CHECK((Spr::hires==0x100)&&(Spr::lores==0x200)&&(Spr::collis==0x400)); //screen_convert_accelerator
  CHECK((Spr::hires_scale==1)||(Spr::hires_scale==2)||(Spr::hires_scale==4)||(Spr::hires_scale==8));
  CHECK((Spr::lores_scale==1)||(Spr::lores_scale==2)||(Spr::lores_scale==4)||(Spr::lores_scale==8));
  CHECK((Spr::collis_scale==1)||(Spr::collis_scale==2)||(Spr::collis_scale==4)||(Spr::collis_scale==8));
  Screen::convert_accelerator[1]=rot_tab[Spr::hires_scale];
  Screen::convert_accelerator[2]=rot_tab[Spr::lores_scale];
  Screen::convert_accelerator[4]=rot_tab[Spr::collis_scale];

  Sprite::first.next=Sprite::first.prev=&Sprite::first;

  Video::work_mode=work_mode;
  Video::use_320x200=use_320x200;
  Video::use_640x400=use_640x400;
  Video::init();
  Comm::quit_me(quit,"*spr","log mmu xio");
}

void Spr::shutdown_video()
{
  Video::quit();
}

void Spr::quit (void)
{
  shutdown_video();
}

extern "C" int _pconv (unsigned char *def, Tool &t);

uint64_t Sprite::next_render_id=0;
uint64_t Sprite::render_asset() const { return data->render_id; }
uint64_t Sprite::render_revision() const { return data->revision; }
size_t Sprite::definition_extent(int type,const unsigned char* def) const {
  if(!data || !def || (type!=Spr::hires && type!=Spr::lores && type!=Spr::collis)) return 0;
  int i=type==Spr::hires?0:type==Spr::lores?1:2;
  auto base=reinterpret_cast<uintptr_t>(rledata[i]);
  auto p=reinterpret_cast<uintptr_t>(def);
  if(!base || p<base || p-base>=data->rle_size[i]) return 0;
  // Stop at the next definition in this allocation, not merely its end.
  size_t end=data->rle_size[i];
  for(int j=0;j<data->phases;++j) {
    const auto& t=i==0?phase[j].hires:i==1?phase[j].lores:phase[j].collis;
    for(int k=0;k<2;++k) {
      auto q=reinterpret_cast<uintptr_t>(t.def[k]);
      if(q>p && q-base<end) end=q-base;
    }
  }
  return end-(p-base);
}

// Bounded, render-only size memo. Asset IDs are never reused; a revision
// change (including convert) forces the original checked scan again. The
// pointer is compared, never dereferenced on a hit, and no bytes are retained.
size_t Sprite::rgb_definition_size(int type,const unsigned char* def,int ph,int mirror) const {
  if(!data || !def || ph<0 || ph>=data->phases || mirror<0 || mirror>1) return 0;
  struct Entry { uint64_t id=0,revision=0; const unsigned char* def=nullptr; size_t size=0; int type=0; };
  static Entry cache[4096];
  const uint64_t id=data->render_id+uint64_t(ph)*6+uint64_t(mirror);
  Entry& e=cache[(id^(id>>12))&4095];
  if(e.id==id && e.revision==data->revision && e.def==def && e.type==type) {
    if(vd_gl_profile_enabled()) vd_gl_profile_rle_size(true,0);
    return e.size;
  }
  const auto extent=definition_extent(type,def);
  size_t n=0,valid=0;
  while(n+2<=extent) {
    const unsigned len=unsigned(def[n])|(unsigned(def[n+1])<<8);
    n+=2;
    if(len==0xffff) { valid=n; break; }
    if(len>=0x8000 || len>extent-n) break;
    n+=len;
  }
  e={id,data->revision,def,valid,type};
  if(vd_gl_profile_enabled()) vd_gl_profile_rle_size(false,n);
  return valid;
}

void Spr::prepare_gpu_atlas()
{
  if(!vd_gl_atlas_available()) return;
  std::vector<VdGlAtlasSource> sources;
  for(auto* data=Sprite::first.next;data!=&Sprite::first;data=data->next) {
    browser_poll(); // gather CPU-side sources before the uninterrupted GL upload
    if(!data->hires_base || !data->rle_size[0]) continue;
    const auto base=reinterpret_cast<uintptr_t>(data->hires_base);
    std::vector<size_t> offsets;
    for(int p=0;p<data->phases;++p)
      for(int m=0;m<2;++m) {
        const auto addr=reinterpret_cast<uintptr_t>(data->phase[p].hires.def[m]);
        if(addr>=base && addr-base<data->rle_size[0]) offsets.push_back(addr-base);
      }
    std::sort(offsets.begin(),offsets.end());
    offsets.erase(std::unique(offsets.begin(),offsets.end()),offsets.end());
    for(int p=0;p<data->phases;++p) {
      const auto& t=data->phase[p].hires;
      const int w=t.real_r-t.real_l,h=t.real_d-t.real_u;
      if(w<=0 || h<=0) continue;
      for(int m=0;m<2;++m) {
        const auto addr=reinterpret_cast<uintptr_t>(t.def[m]);
        if(addr<base || addr-base>=data->rle_size[0]) continue;
        const auto offset=size_t(addr-base);
        const auto next=std::upper_bound(offsets.begin(),offsets.end(),offset);
        const auto end=next==offsets.end()?data->rle_size[0]:*next;
        sources.push_back({data->render_id+uint64_t(p)*6+uint64_t(m),
                           data->revision,t.def[m],end-offset,w,h});
      }
    }
  }
  vd_gl_prepare_atlas(sources.data(),sources.size());
}

void Sprite::convert (Tool &t)
{
  vd_gl_asset_invalidate(data->render_id,uint64_t(data->phases)*6);
  ++data->revision;
  for (int i=0; i<phases; i++)
  {
    if (phase[i].hires.def[0]) {
      _pconv (phase[i].hires.def[0], t);
      if (phase[i].hires.def[1]!=phase[i].hires.def[0]) _pconv (phase[i].hires.def[1], t);
    }
    if (phase[i].lores.def[0]) {
      _pconv (phase[i].lores.def[0], t);
      if (phase[i].lores.def[1]!=phase[i].lores.def[0]) _pconv (phase[i].lores.def[1], t);
    }
    if (phase[i].collis.def[0]) {
      _pconv (phase[i].collis.def[0], t);
      if (phase[i].collis.def[1]!=phase[i].collis.def[0]) _pconv (phase[i].collis.def[1], t);
    }
  }
}

Phase &Sprite::poper (int ph)
{
  if (name==NULL)
    FAILURE (F_snotinit);
  if ((ph<0)||(ph>=phases))
    FAILURE (F_outrange,name,ph);
  return (phase[ph]);
}

Sprite::Sprite ()
{
  data=NULL;
  phase=NULL;
  name=NULL;
  rledata[0]=rledata[1]=rledata[2]=NULL;
}

void Sprite::clone (const Sprite *dst, const Sprite *src)
{
  if (src->data==NULL)
    FAILURE(F_cantcopy);
  src->data->owners++;
  memcpy((void*)dst,(void*)src,sizeof(Sprite));
}

Sprite::~Sprite ()
{
  free();
}

static char unksp[]="unknown sprite";

void Sprite::free (void)
{
  if (data)
  {
    data->owners--;
    if(data->owners==0)
    {
      vd_gl_asset_invalidate(data->render_id,uint64_t(data->phases)*6);
      data->next->prev=data->prev;
      data->prev->next=data->next;

      Heap::free(data,FILE_LINE);
      if (rledata[0])
      {
        Heap::free(rledata[0],FILE_LINE);
      }
      if (rledata[1])
      {
        Heap::free(rledata[1],FILE_LINE);
      }
      if (rledata[2])
      {
        Heap::free(rledata[2],FILE_LINE);
      }
      data=NULL;
      phase=NULL;
      name=NULL;
      rledata[0]=rledata[1]=rledata[2]=NULL;
    }
  }
}

extern "C" int _ptouch (unsigned char *def);
static char *yesno[]={"no","yes"};

void Spr::touch (int totouch)
{
  (void)totouch;
  return;
#if 0
  MESSAGE("touching all definitions (hires:%s, lores:%s, collis:%s)...",
    yesno[(totouch&Spr::hires)?1:0],
    yesno[(totouch&Spr::lores)?1:0],
    yesno[(totouch&Spr::collis)?1:0]);
  int hs=0,ls=0,cs=0;

  int snum=0;
  for (Sprite::Data *ptr=Sprite::first.next; ptr!=&Sprite::first; ptr=ptr->next)
  {
    int phases=ptr->phases;
    Phase *phase=ptr->phase;
    for (int i=0; i<phases; i++)
    {
      if ((totouch&Spr::hires)&&phase[i].hires.def[0]) {
        hs+=_ptouch (phase[i].hires.def[0]);
        if (phase[i].hires.def[1]!=phase[i].hires.def[0]) 
          hs+=_ptouch (phase[i].hires.def[1]);
      }
      if ((totouch&Spr::lores)&&phase[i].lores.def[0]) {
        ls+=_ptouch (phase[i].lores.def[0]);
        if (phase[i].lores.def[1]!=phase[i].lores.def[0]) 
          ls+=_ptouch (phase[i].lores.def[1]);
      }
      if ((totouch&Spr::collis)&&phase[i].collis.def[0]) {
        cs+=_ptouch (phase[i].collis.def[0]);
        if (phase[i].collis.def[1]!=phase[i].collis.def[0]) 
          cs+=_ptouch (phase[i].collis.def[1]);
      }
    }
    snum++;
  }
  MESSAGE("...%d bytes of %d sprites touched (h:%d l:%d c:%d)",hs+ls+cs,snum,hs,ls,cs);
#endif
}

extern "C" int _pcsum (unsigned char *def);
static int last_csum;

int Spr::calculate_csum (void)
{
  int csum=0;
  for (Sprite::Data *ptr=Sprite::first.next; ptr!=&Sprite::first; ptr=ptr->next)
  {
    int phases=ptr->phases;
    Phase *phase=ptr->phase;
    for (int i=0; i<phases; i++)
    {
      if (phase[i].hires.def[0]) {
        csum+=_pcsum (phase[i].hires.def[0]);
        if (phase[i].hires.def[1]!=phase[i].hires.def[0]) 
          csum+=_pcsum (phase[i].hires.def[1]);
      }
      if (phase[i].lores.def[0]) {
        csum+=_pcsum (phase[i].lores.def[0]);
        if (phase[i].lores.def[1]!=phase[i].lores.def[0]) 
          csum+=_pcsum (phase[i].lores.def[1]);
      }
      if (phase[i].collis.def[0]) {
        csum+=_pcsum (phase[i].collis.def[0]);
        if (phase[i].collis.def[1]!=phase[i].collis.def[0]) 
          csum+=_pcsum (phase[i].collis.def[1]);
      }
    }
  }
  return(csum);
}

void Spr::make_csum (void)
{
  MESSAGE("making csum of all sprites...");
  last_csum=calculate_csum();
  MESSAGE("...csum value %08X saved",last_csum);
}

void Spr::check_csum (void)
{
  MESSAGE("checking csum of all sprites...");
  int csum=calculate_csum();
  MESSAGE("...csum value %08X (saved value %08X)",csum,last_csum);
  CHECK(csum==last_csum);
}
                        
// Port: the engine switch sprite_dump=1 describes every sprite and palette built, for comparison
// with the original's prebuilt caches (tests/check_sprites.cmake, tools/archive/ffarchive.py
// sprites). Two files in the preferences directory get one line per load, keyed by the manifest
// path of the first target: sprite_bounds.txt the phase bounds (data=0), sprite_data.txt the
// size and CRC-32 of the pixel data and palette tables (data=1).
void Spr::dump_printf (int data, const char *fmt, ...)
{
  static FILE *f[2]={NULL,NULL};
  static const char *names[2]={"sprite_bounds.txt","sprite_data.txt"};
  if (!dump)
    return;
  if (!f[data])
  {
    char path[_MAX_PATH];
    snprintf(path,sizeof(path),"%s%s",Comm::pref_path,names[data]);
    if (!(f[data]=fopen(path,"w")))
      return;
  }
  va_list args;
  va_start(args,fmt);
  vfprintf(f[data],fmt,args);
  va_end(args);
  fflush(f[data]);
}

// CRC-32 as zlib computes it (polynomial 0xEDB88320).
unsigned Spr::crc32 (const void *buf, int size)
{
  static unsigned table[256];
  if (!table[1])
    for (unsigned n=0; n<256; n++)
    {
      unsigned c=n;
      for (int k=0; k<8; k++)
        c=(c&1) ?0xEDB88320u^(c>>1) :c>>1;
      table[n]=c;
    }
  unsigned c=0xFFFFFFFFu;
  const unsigned char *p=(const unsigned char*)buf;
  for (int i=0; i<size; i++)
    c=table[(c^p[i])&0xFF]^(c>>8);
  return c^0xFFFFFFFFu;
}
