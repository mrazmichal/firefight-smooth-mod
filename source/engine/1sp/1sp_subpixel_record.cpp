#include "1sp_subpixel_record.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <unordered_map>

namespace ff_subpixel {
namespace {
constexpr std::size_t max_pixels=8u*1024u*1024u, max_tables=4u*1024u*1024u;
constexpr std::size_t max_commands=65536u, max_refs=4u*1024u*1024u;
constexpr double fixed=65536.0;
Frame current;
Target root{};
bool backend=false, recording=false, valid=false, complete=false;
const char* reason="";
Statistics counters;
struct TableEntry { std::size_t offset,size; };
std::vector<TableEntry> table_entries;
// Intern by content, not by sprite pointer: definitions and tools can be mutated
// or reused within a frame. A hash collision is always resolved by exact comparison.
void fail(const char* why);
struct BitmapEntry { std::size_t offset,size; };
std::unordered_multimap<std::uint64_t,BitmapEntry> bitmap_entries;
std::uint64_t bitmap_hash(const std::vector<std::uint16_t>& bitmap) {
  std::uint64_t h=14695981039346656037ull;
  for (auto v:bitmap) { h^=v; h*=1099511628211ull; }
  return h;
}
int intern_bitmap(const std::vector<std::uint16_t>& bitmap) {
  const auto hash=bitmap_hash(bitmap);
  const auto range=bitmap_entries.equal_range(hash);
  for (auto it=range.first;it!=range.second;++it) {
    const auto& e=it->second;
    if (e.size==bitmap.size()&&std::equal(bitmap.begin(),bitmap.end(),current.pixels.begin()+e.offset)) {
      ++counters.bitmap_reuses;
      return static_cast<int>(e.offset);
    }
  }
  if (bitmap.size()>max_pixels-current.pixels.size()) {
    fail("sprite capture budget"); return -1;
  }
  const auto offset=current.pixels.size();
  current.pixels.insert(current.pixels.end(),bitmap.begin(),bitmap.end());
  bitmap_entries.emplace(hash,BitmapEntry{offset,bitmap.size()});
  return static_cast<int>(offset);
}

void fail(const char* why) {
  if (valid) { valid=false; reason=why; }
}
bool inside_root(const std::uint8_t* p) {
  if (!root.data||!p) return false;
  const auto a=reinterpret_cast<std::uintptr_t>(p);
  const auto b=reinterpret_cast<std::uintptr_t>(root.data);
  return a>=b && a-b<static_cast<std::size_t>(root.pitch)*root.height;
}
bool locate(const Target& t,int& x,int& y) {
  if (!recording||!valid||!inside_root(t.data)) return false;
  const auto off=reinterpret_cast<std::uintptr_t>(t.data)-reinterpret_cast<std::uintptr_t>(root.data);
  x=static_cast<int>(off%root.pitch); y=static_cast<int>(off/root.pitch);
  if (t.pitch!=root.pitch||t.width<0||t.height<0||
      x+t.width>root.width||y+t.height>root.height) {
    fail("unsupported display sub-screen layout"); return false;
  }
  return true;
}
int table_offset(Operation op,const std::uint8_t* table) {
  std::size_t size=0;
  if (op==Operation::source_tool||op==Operation::destination_tool) size=256;
  if (op==Operation::transparency70||op==Operation::transparency30) size=65536;
  if (!size) return 0;
  if (!table) { fail("missing palette effect table"); return 0; }
  for (const auto& e:table_entries)
    if (e.size==size&&!std::memcmp(current.tables.data()+e.offset,table,size))
      return static_cast<int>(e.offset);
  if (current.tables.size()+size>max_tables) { fail("palette table budget"); return 0; }
  const auto offset=current.tables.size();
  current.tables.insert(current.tables.end(),table,table+size);
  table_entries.push_back({offset,size});
  return static_cast<int>(offset);
}
bool covered(const Frame& f,const Command& c,int x,int y,std::uint8_t& src) {
  if (x<c.clip[0]||y<c.clip[1]||x>=c.clip[2]||y>=c.clip[3]||
      x<c.rect[0]||y<c.rect[1]||x>=c.rect[0]+c.rect[2]||y>=c.rect[1]+c.rect[3])
    return false;
  if (c.params[2]<0) { src=static_cast<std::uint8_t>(c.effect[2]); return true; }
  const int block=c.params[3], stride=c.rect[2]/block;
  const auto pos=static_cast<std::size_t>(c.params[2])+
     static_cast<std::size_t>((y-c.rect[1])/block)*stride+(x-c.rect[0])/block;
  const auto v=f.pixels[pos]; src=static_cast<std::uint8_t>(v);
  return (v&256u)!=0;
}
std::uint8_t apply_command(const Frame& f,const Command& c,int x,int y,std::uint8_t dst) {
  std::uint8_t src=0;
  if (!covered(f,c,x,y,src)) return dst;
  const auto op=static_cast<Operation>(c.effect[0]);
  return apply(op,src,dst,f.tables.empty()?nullptr:f.tables.data()+c.effect[1]);
}
void replay(const Command& c) {
  const int x0=std::max({0,c.clip[0],c.rect[0]});
  const int y0=std::max({0,c.clip[1],c.rect[1]});
  const int x1=std::min({current.width,c.clip[2],c.rect[0]+c.rect[2]});
  const int y1=std::min({current.height,c.clip[3],c.rect[1]+c.rect[3]});
  for (int y=y0;y<y1;++y) for (int x=x0;x<x1;++x) {
    auto& d=current.reference[static_cast<std::size_t>(y)*current.width+x];
    d=apply_command(current,c,x,y,d);
  }
}
void add(const Target& t,int x,int y,int w,int h,int block,Operation op,std::uint8_t src,
         const std::uint8_t* table,const std::vector<std::uint16_t>* bitmap,bool guard) {
  int bx,by;
  if (!locate(t,bx,by)||w<=0||h<=0||block<=0) return;
  if (!std::isfinite(t.dx)||!std::isfinite(t.dy)||std::abs(t.dx)>1.01||std::abs(t.dy)>1.01) {
    fail("invalid fractional draw offset"); return;
  }
  const bool full=guard&&bx==0&&by==0&&t.width==root.width&&t.height==root.height;
  const int g=full?2:0;
  if (x+w<=-g||y+h<=-g||x>=t.width+g||y>=t.height+g) return;
  if (current.commands.size()>=max_commands) { fail("draw command budget"); return; }
  int p=-1;
  if (bitmap) {
    if (w%block||h%block||bitmap->size()!=static_cast<std::size_t>(w/block)*(h/block)) {
      fail("invalid bitmap dimensions"); return;
    }
    p=intern_bitmap(*bitmap);
    if (p<0) return;
  }
  const int lut=table_offset(op,table);
  if (!valid) return;
  Command c{{x+bx,y+by,w,h},{bx-g,by-g,bx+t.width+g,by+t.height+g},
    {static_cast<int>(std::llround(t.dx*fixed)),static_cast<int>(std::llround(t.dy*fixed)),p,block},
    {static_cast<int>(op),lut,src,0}};
  current.commands.push_back(c);
  replay(c);
}
int read16(const std::uint8_t*& p) {
  const unsigned v=p[0]|(static_cast<unsigned>(p[1])<<8); p+=2;
  return v>=32768u?static_cast<int>(v)-65536:static_cast<int>(v);
}
} // namespace

std::uint8_t Frame::sample(double x,double y,bool fractional) const {
  if (width<=0||height<=0||base.empty()) return 0;
  const int ix=std::clamp(static_cast<int>(std::floor(x)),0,width-1);
  const int iy=std::clamp(static_cast<int>(std::floor(y)),0,height-1);
  auto dst=base[static_cast<std::size_t>(iy)*width+ix];
  const auto visit=[&](const Command& c) {
    const int sx=static_cast<int>(std::floor(x-(fractional?c.params[0]/fixed:0)));
    const int sy=static_cast<int>(std::floor(y-(fractional?c.params[1]/fixed:0)));
    dst=apply_command(*this,c,sx,sy,dst);
  };
  if (fractional&&!bins.empty()&&x>=0&&y>=0&&x<width&&y<height) {
    const auto bin=static_cast<std::size_t>((iy/tile_size)*tiles_x+ix/tile_size)*2;
    for (std::uint32_t n=0;n<bins[bin+1];++n) visit(commands[refs[bins[bin]+n]]);
  } else for (const auto& c:commands) visit(c);
  return dst;
}
bool Frame::build_bins() {
  tiles_x=(width+tile_size-1)/tile_size; tiles_y=(height+tile_size-1)/tile_size;
  if (tiles_x<=0||tiles_y<=0) return false;
  const auto n=static_cast<std::size_t>(tiles_x)*tiles_y;
  bins.assign(n*2,0);
  const auto each=[&](const Command& c,const auto& fn) {
    const double dx=c.params[0]/fixed,dy=c.params[1]/fixed;
    const int x0=std::max(0,static_cast<int>(std::floor(std::max(c.rect[0],c.clip[0])+dx)));
    const int y0=std::max(0,static_cast<int>(std::floor(std::max(c.rect[1],c.clip[1])+dy)));
    const int x1=std::min(width,static_cast<int>(std::ceil(std::min(c.rect[0]+c.rect[2],c.clip[2])+dx)));
    const int y1=std::min(height,static_cast<int>(std::ceil(std::min(c.rect[1]+c.rect[3],c.clip[3])+dy)));
    if (x0>=x1||y0>=y1) return;
    for (int y=y0/tile_size;y<=(y1-1)/tile_size;++y)
      for (int x=x0/tile_size;x<=(x1-1)/tile_size;++x)
        fn(static_cast<std::size_t>(y*tiles_x+x)*2);
  };
  for (const auto& c:commands) each(c,[&](std::size_t i){ ++bins[i+1]; });
  std::size_t total=0;
  for (std::size_t i=0;i<bins.size();i+=2) {
    bins[i]=static_cast<std::uint32_t>(total); total+=bins[i+1];
    if (total>max_refs) return false;
  }
  refs.resize(total);
  std::vector<std::uint32_t> used(n,0);
  for (std::size_t id=0;id<commands.size();++id)
    each(commands[id],[&](std::size_t i){ refs[bins[i]+used[i/2]++]=static_cast<std::uint32_t>(id); });
  return true;
}

void reset_statistics() { counters={}; }
Statistics statistics() { return counters; }
void note_presented(bool success) { if (success) ++counters.presented; else ++counters.fallback; }
void set_backend_available(bool enabled) { backend=enabled; if (!enabled) cancel(); }
bool backend_available() { return backend; }
bool begin(const Target& t) {
  cancel();
  if (!backend||!t.data||t.width<=0||t.height<=0||t.pitch<t.width||
      static_cast<std::size_t>(t.width)*t.height>max_pixels) return false;
  root=t; root.dx=root.dy=0;
  current.width=t.width; current.height=t.height;
  current.base.resize(static_cast<std::size_t>(t.width)*t.height);
  for (int y=0;y<t.height;++y)
    std::memcpy(current.base.data()+static_cast<std::size_t>(y)*t.width,t.data+static_cast<std::size_t>(y)*t.pitch,t.width);
  current.reference=current.base;
  current.commands.clear(); current.pixels.clear(); current.tables.clear();
  current.bins.clear(); current.refs.clear(); table_entries.clear(); bitmap_entries.clear();
  reason=""; valid=recording=true; ++counters.attempted; return true;
}
void finish(const Target& t) {
  if (!recording) return;
  recording=false;
  if (valid&&(t.data!=root.data||t.width!=root.width||t.height!=root.height||t.pitch!=root.pitch))
    fail("display changed during capture");
  if (valid) for (int y=0;y<root.height;++y)
    if (std::memcmp(root.data+static_cast<std::size_t>(y)*root.pitch,
                    current.reference.data()+static_cast<std::size_t>(y)*root.width,root.width)) {
      fail("legacy framebuffer differs from captured draws"); break;
    }
  if (valid&&!current.build_bins()) fail("tile command budget");
  complete=valid;
  counters.peak_bitmap_pixels=std::max(counters.peak_bitmap_pixels,static_cast<unsigned>(current.pixels.size()));
  if (valid) ++counters.matched; else ++counters.fallback;
}
void cancel() { recording=valid=complete=false; root={}; }
bool active() { return recording&&valid; }
bool ready() { return complete; }
const Frame& frame() { return current; }
const char* failure_reason() { return reason; }
void invalidate(const Target& t,const char* why) { if (recording&&inside_root(t.data)) fail(why); }

void rectangle(const Target& t,int x,int y,int w,int h,Operation op,std::uint8_t src,
               const std::uint8_t* table) {
  add(t,x,y,w,h,1,op,src,table,nullptr,true);
}
void sprite(const Target& t,int x,int y,int w,int h,int block,bool vmirror,
            const std::uint8_t* def,int op,const std::uint8_t* uses) {
  int bx,by;
  if (!locate(t,bx,by)||op==7||w<=0||h<=0) return;
  if (x+w<=-2||y+h<=-2||x>=t.width+2||y>=t.height+2) return;
  if (!def||block<=0||w%block||h%block||static_cast<std::size_t>(w/block)*(h/block)>max_pixels) {
    fail("invalid sprite capture dimensions"); return;
  }
  const int sw=w/block,sh=h/block;
  std::vector<std::uint16_t> bitmap(static_cast<std::size_t>(sw)*sh,0);
  const auto* row=def;
  for (int r=0;r<sh;++r) {
    const auto* p=row;
    const int len=read16(p);
    if (len==-1) break;
    if (len<0) { fail("invalid RLE row"); return; }
    const auto* next=p+len;
    if (len) {
      if (len<2) { fail("invalid RLE row length"); return; }
      const int runs=read16(p); int pos=0;
      if (runs<=0) { fail("invalid RLE run count"); return; }
      for (int n=0;n<runs;++n) {
        if (next-p<4) { fail("invalid RLE run"); return; }
        const int skip=read16(p);
        if (skip<0) { fail("overlapping RLE runs require reference path"); return; }
        pos+=skip; const int count=read16(p), length=count<0?-count:count;
        const int bytes=count>0?count:1;
        if (pos<0||pos+length>sw||next-p<bytes) { fail("invalid RLE coverage"); return; }
        if (count==0&&block==1&&(op==5||op==6)&&x>=0&&y>=0&&x+w<=t.width&&y+h<=t.height) {
          fail("legacy zero-length effect run requires reference path"); return;
        }
        auto* dest=bitmap.data()+static_cast<std::size_t>(vmirror?sh-1-r:r)*sw+pos;
        for (int j=0;j<length;++j) dest[j]=static_cast<std::uint16_t>(256u|p[count>0?j:0]);
        pos+=length; p+=bytes;
      }
    }
    row=next;
  }
  Operation effect=Operation::opaque; const std::uint8_t* lut=nullptr;
  switch (op) {
    case 0: break;
    case 1:
      if (!uses) { fail("missing shape color"); return; }
      for (auto& v:bitmap) if (v&256u) v=static_cast<std::uint16_t>(256u|*uses);
      break;
    case 2: effect=Operation::source_tool; lut=uses; break;
    case 3: effect=Operation::destination_tool; lut=uses; break;
    case 4: {
      if (!uses||inside_root(uses)||static_cast<std::size_t>(w)*h>max_pixels) {
        fail("shape-copy from display or invalid source"); return;
      }
      std::vector<std::uint16_t> expanded(static_cast<std::size_t>(w)*h,0);
      for (int j=0;j<h;++j) for (int i=0;i<w;++i)
        if (x+i>=0&&x+i<t.width&&y+j>=0&&y+j<t.height&&
            (bitmap[static_cast<std::size_t>(j/block)*sw+i/block]&256u))
          expanded[static_cast<std::size_t>(j)*w+i]=static_cast<std::uint16_t>(256u|uses[static_cast<std::size_t>(y+j)*t.pitch+x+i]);
      add(t,x,y,w,h,1,Operation::opaque,0,nullptr,&expanded,false); return;
    }
    case 5: effect=Operation::transparency70; lut=uses; break;
    case 6: effect=Operation::transparency30; lut=uses; break;
    default: fail("unsupported blitter operation"); return;
  }
  add(t,x,y,w,h,block,effect,0,lut,&bitmap,true);
}
void copy(const Target& t,int x,int y,int w,int h,const std::uint8_t* src,int pitch,int transparent) {
  if (recording&&valid&&inside_root(src)) { fail("copy from display requires reference path"); return; }
  int bx,by;
  if (!locate(t,bx,by)||w<=0||h<=0) return;
  if (!src||pitch<w||static_cast<std::size_t>(w)*h>max_pixels) {
    fail("unsupported display copy"); return;
  }
  std::vector<std::uint16_t> bitmap(static_cast<std::size_t>(w)*h,0);
  for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
    auto v=src[static_cast<std::size_t>(j)*pitch+i];
    if (v!=transparent) bitmap[static_cast<std::size_t>(j)*w+i]=static_cast<std::uint16_t>(256u|v);
  }
  add(t,x,y,w,h,1,Operation::opaque,0,nullptr,&bitmap,false);
}
void font(const std::uint8_t* p,int pitch,const unsigned short* rows,int height,int block,std::uint8_t ink) {
  if (!recording||!valid||!inside_root(p)) return;
  if (!rows||height<=0||block<=0||(pitch!=root.pitch&&pitch!=-root.pitch)) {
    fail("unsupported display font"); return;
  }
  const auto off=reinterpret_cast<std::uintptr_t>(p)-reinterpret_cast<std::uintptr_t>(root.data);
  const int x=static_cast<int>(off%root.pitch), y=static_cast<int>(off/root.pitch);
  constexpr int sw=16;
  std::vector<std::uint16_t> bitmap(static_cast<std::size_t>(sw)*height,0);
  for (int j=0;j<height;++j) for (int i=0;i<sw;++i)
    if (rows[j]&(1u<<i)) bitmap[static_cast<std::size_t>(pitch<0?height-1-j:j)*sw+i]=static_cast<std::uint16_t>(256u|ink);
  add(root,x,pitch<0?y-height*block+1:y,sw*block,height*block,block,Operation::opaque,0,nullptr,&bitmap,false);
}
} // namespace ff_subpixel
