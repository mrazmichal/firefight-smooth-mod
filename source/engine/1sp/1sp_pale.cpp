#include "1sp_hdrs.h"
#include "1sp_gl.h"

//----- komunikaty -----------------------------------------------------------

#if HI_DEBUG
static char F_colover[] = "%d,%d,%d invalid color values";
#endif

//----- stale i zmienne ------------------------------------------------------

extern int ccpower_tab[256];
extern char rgb2bw [192];

//----- operacje na kolorze --------------------------------------------------

Color::Color (int _r, int _g, int _b)
{
#if HI_DEBUG
  if ((_r<0)||(_r>63)) FAILURE(F_colover,_r,_g,_b);
  if ((_g<0)||(_g>63)) FAILURE(F_colover,_r,_g,_b);
  if ((_b<0)||(_b>63)) FAILURE(F_colover,_r,_g,_b);
#endif
  rgb=(_r&0xff)|((_g&0xff)<<8)|((_b&0xff)<<16);
}

int Color::distance (Color &c)
{
  int result;
  int c1=rgb;
  int c2=c.rgb;
  // Was x86 asm: each channel difference is taken modulo 256 (8-bit register
  // arithmetic) and indexes ccpower_tab.
  result =ccpower_tab[(unsigned char)(c1-c2)];
  result+=ccpower_tab[(unsigned char)((c1>>8)-(c2>>8))];
  result+=ccpower_tab[(unsigned char)((c1>>16)-(c2>>16))];
  return(result);
}

//----- narzedzia i przezroczystosc -----------------------------------------------------

// Deferred CPU tables must use the palette that was current when the effect
// was configured, even if a different mission/title palette is now active.
// Share identical snapshots; cache only colors actually requested on fallback.
struct LegacyEffectPalette {
  Color colors[256];
  int first=Video::min_color,last=Video::max_color;
  // Zero is a cache miss; the normal game palette starts at index 10.
  std::vector<unsigned char> cache;
  bool matches() {
    if(first!=Video::min_color||last!=Video::max_color) return false;
    for(int i=0;i<256;++i) if(colors[i]!=Video::palette[i]) return false;
    return true;
  }
  int closest(Color c) {
    if(cache.empty()) cache.resize(64*64*64,0);
    auto& entry=cache[c.rval()+64*c.gval()+4096*c.bval()];
    if(entry!=0) return entry;
    int best=0,dist=99999;
    for(int i=first;i<last;++i) {
      int d=c.distance(colors[i]);
      if(d<dist) { best=i; dist=d; if(!d) break; }
    }
    entry=static_cast<unsigned char>(best);
    return best;
  }
};

static std::shared_ptr<LegacyEffectPalette> effect_palette()
{
  static std::weak_ptr<LegacyEffectPalette> last;
  auto snapshot=last.lock();
  if(!snapshot||!snapshot->matches()) {
    snapshot=std::make_shared<LegacyEffectPalette>();
    for(int i=0;i<256;++i) snapshot->colors[i]=Video::palette[i];
    last=snapshot;
  }
  return snapshot;
}

void Tool::configure(ff_render::RgbEffect effect,int power,Color from,Color to)
{
  pending_palette.reset();
  lut_state.changed();
  effect_=effect;
  legacy_power=power;
  legacy_from=from;
  legacy_to=to;
  if(vd_gl_rgb_requested()) pending_palette=effect_palette();
  else build_table(nullptr);
}

void Tool::brightness(int power)
{
  power=(power*256)/100;
  configure({ff_render::RgbEffectKind::brightness,float(power)/256.0f},power);
}

void Tool::glass(Color col,int power)
{
  power=(power*256)/100;
  configure({ff_render::RgbEffectKind::tint,float(power)/256.0f,
    col.rval()*4/255.0f,col.gval()*4/255.0f,col.bval()*4/255.0f},power,col);
}

void Tool::glass(Color from,Color to)
{
  configure({ff_render::RgbEffectKind::gradient,0,
    from.rval()*4/255.0f,from.gval()*4/255.0f,from.bval()*4/255.0f,
    to.rval()*4/255.0f,to.gval()*4/255.0f,to.bval()*4/255.0f},0,from,to);
}

void Tool::ensure_table() const
{
  if(pending_palette) {
    build_table(pending_palette.get());
    pending_palette.reset();
  }
}

void Tool::build_table(LegacyEffectPalette* snapshot) const
{
  Color* palette=snapshot?snapshot->colors:Video::palette;
  auto closest=[&](Color c){return snapshot?snapshot->closest(c):Video::closest(c);};
  using K=ff_render::RgbEffectKind;
  const auto kind=effect_.kind;
  const int power=legacy_power;
  Color from=legacy_from,to=legacy_to;
  if(kind==K::brightness) {
    // Match the legacy integer rounding, including negative brightness.
    for(int i=0;i<256;++i) {
      auto channel=[&](int v){return std::clamp(v+v*power/256,0,63);};
      conv[i]=static_cast<unsigned char>(closest(Color(channel(palette[i].rval()),
        channel(palette[i].gval()),channel(palette[i].bval()))));
    }
  } else if(kind==K::tint) {
    for(int i=0;i<256;++i) {
      Color c(palette[i].rval()+((from.rval()-palette[i].rval())*power)/256,
              palette[i].gval()+((from.gval()-palette[i].gval())*power)/256,
              palette[i].bval()+((from.bval()-palette[i].bval())*power)/256);
      conv[i]=static_cast<unsigned char>(closest(c));
    }
  } else if(kind==K::gradient) {
    unsigned char filter[64];
    for(int i=0;i<256;i+=4) {
      Color c(from.rval()+((to.rval()-from.rval())*i)/256,
              from.gval()+((to.gval()-from.gval())*i)/256,
              from.bval()+((to.bval()-from.bval())*i)/256);
      filter[i/4]=static_cast<unsigned char>(closest(c));
    }
    for(int i=0;i<256;++i)
      conv[i]=filter[rgb2bw[palette[i].rval()+palette[i].gval()+palette[i].bval()]];
  }
}

void Tool::negative (int power)
{
  pending_palette.reset();
  lut_state.changed();
  effect_={};
  int i;
  power=(power*256)/100;
  for (i=0; i<256; i++)
  {
    Color c=Color(
      Video::palette[i].rval()+(((63-Video::palette[i].rval())-Video::palette[i].rval())*power)/256,
      Video::palette[i].gval()+(((63-Video::palette[i].gval())-Video::palette[i].gval())*power)/256,
      Video::palette[i].bval()+(((63-Video::palette[i].bval())-Video::palette[i].bval())*power)/256);
    conv[i]=(char)Video::closest(c);
  }
}

void Tsp::update (void)
{
  pending_palette.reset();
  lut_state.changed();
  if(vd_gl_rgb_requested()) pending_palette=effect_palette();
  else build_table(nullptr);
}

void Tsp::ensure_table() const
{
  if(pending_palette) {
    build_table(pending_palette.get());
    pending_palette.reset();
  }
}

void Tsp::build_table(LegacyEffectPalette* snapshot) const
{
  Color* palette=snapshot?snapshot->colors:Video::palette;
  auto closest=[&](Color c){return snapshot?snapshot->closest(c):Video::closest(c);};
  int c,s;
  double sm=double(66)/100;
  double cm=1-sm;

  Color smt[256];
  Color cmt[256];

  for(s=0; s<256; s++)
  {
    smt[s]=Color(
      (int)(palette[s].rval()*sm),
      (int)(palette[s].gval()*sm),
      (int)(palette[s].bval()*sm));
  }

  for(c=0; c<256; c++)
  {
    cmt[c]=Color(
      (int)(palette[c].rval()*cm),
      (int)(palette[c].gval()*cm),
      (int)(palette[c].bval()*cm));
  }

  for(c=0; c<256; c++)
    for(s=0; s<256; s++)
    {
      Color color(cmt[c].rval()+smt[s].rval(),cmt[c].gval()+smt[s].gval(),cmt[c].bval()+smt[s].bval());
      conv[c*256+s]=(char)closest(color);
    }
}

