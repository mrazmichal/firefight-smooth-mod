#include "1sp_hdrs.h"
#include "1sp_vide.h"
#include "1sp_gl.h"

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

void Spr::quit (void)
{
  Video::quit();
}

extern "C" int _pconv (unsigned char *def, Tool &t);

uint64_t Sprite::gpu_next_id=1;

bool Sprite::gpu_definition_key(int p, int type, int mirror, uint64_t &id, uint64_t &revision) const
{
  if (!data || p<0 || p>=data->phases) return false;
  int slot;
  switch (type) {
  case Spr::hires: slot=0; break;
  case Spr::lores: slot=1; break;
  case Spr::collis: return false;
  default: return false;
  }
  id=data->gpu_first_id+uint64_t(p)*6+slot*2+(mirror&1);
  revision=data->gpu_revision;
  return true;
}

bool Sprite::gpu_definition_span(int p, int type, int mirror,
    const unsigned char *&bytes, size_t &size) const
{
  bytes=NULL;
  size=0;
  if (!data || p<0 || p>=data->phases) return false;
  int slot;
  switch (type) {
  case Spr::hires: slot=0; break;
  case Spr::lores: slot=1; break;
  case Spr::collis: slot=2; break;
  default: return false;
  }
  const unsigned char *base=rledata[slot];
  const size_t capacity=data->rle_sizes[slot];
  if (!base || !capacity) return false;
  const Phase::Type &t=slot==0 ? phase[p].hires : slot==1 ? phase[p].lores : phase[p].collis;
  const unsigned char *def=t.def[mirror&1];
  if (!def) return false;
  // Integer addresses avoid relational comparisons of unrelated pointers.
  const uintptr_t start=(uintptr_t)base, addr=(uintptr_t)def;
  if (addr<start || addr-start>=capacity) return false;
  size_t end=capacity;
  for (int i=0; i<data->phases; ++i) {
    const Phase::Type &other=slot==0 ? phase[i].hires : slot==1 ? phase[i].lores : phase[i].collis;
    for (int j=0; j<2; ++j) {
      const uintptr_t next=(uintptr_t)other.def[j];
      if (next>addr && next-start<end) end=next-start;
    }
  }
  bytes=def;
  size=end-(addr-start);
  return true;
}

void Sprite::convert (Tool &t)
{
  if (data) {
    vd_gl_asset_invalidate(data->gpu_first_id,uint64_t(data->phases)*6);
    ++data->gpu_revision;
  }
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
      vd_gl_asset_invalidate(data->gpu_first_id,uint64_t(data->phases)*6);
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
    }
    data=NULL;
    phase=NULL;
    name=NULL;
    rledata[0]=rledata[1]=rledata[2]=NULL;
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
