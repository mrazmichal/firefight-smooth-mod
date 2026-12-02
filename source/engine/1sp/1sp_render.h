#pragma once
// Backend-neutral indexed surfaces. Single render-thread contract.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>
#include <limits>
#include "1sp_gpu_rle.h"

namespace ff_render {
enum class Role { cpu, visual, synchronized };
enum class Authority { cpu, gpu, both, invalid };
struct Rect { int x=0,y=0,w=0,h=0; };
inline bool contains(Rect a, Rect b) {
  return b.x>=a.x && b.y>=a.y && b.w>=0 && b.h>=0 &&
    int64_t(b.x)+b.w<=int64_t(a.x)+a.w &&
    int64_t(b.y)+b.h<=int64_t(a.y)+a.h;
}
class SurfaceStorage {
  int w_,h_,stride_;
  Role role_;
  Authority authority_;
  uint64_t generation_=1;
  std::vector<uint8_t> bytes_;
  uint8_t* borrowed_=nullptr;
  static size_t size(int w,int h,int stride) {
    if(w<=0 || h<=0 || stride<w || size_t(h)>std::numeric_limits<size_t>::max()/size_t(stride))
      throw std::invalid_argument("surface dimensions");
    return size_t(h)*size_t(stride);
  }
public:
  SurfaceStorage(int w,int h,int stride,Role role=Role::cpu):
    w_(w),h_(h),stride_(stride),role_(role),
    authority_(role==Role::visual?Authority::invalid:Authority::cpu),
    bytes_(role==Role::visual?0:size(w,h,stride)) { size(w,h,stride); }
  // Transitional wrapper: external owner must invalidate before freeing memory.
  SurfaceStorage(uint8_t* memory,int w,int h,int stride):
    w_(w),h_(h),stride_(stride),role_(Role::cpu),authority_(Authority::cpu),borrowed_(memory) {
    size(w,h,stride);
    if(!memory) throw std::invalid_argument("null external surface");
  }
  void invalidateExternal() {
    if(!borrowed_) return;
    borrowed_=nullptr; authority_=Authority::invalid; ++generation_;
  }
  bool wraps(const uint8_t* memory,int w,int h,int stride) const {
    return borrowed_ && borrowed_==memory && w_==w && h_==h && stride_==stride;
  }
  SurfaceStorage(const SurfaceStorage&)=delete;
  SurfaceStorage& operator=(const SurfaceStorage&)=delete;
  Rect bounds() const { return {0,0,w_,h_}; }
  int stride() const { return stride_; }
  Role role() const { return role_; }
  Authority authority() const { return authority_; }
  uint64_t generation() const { return generation_; }
  // Pointers are immediate-use borrows only; never retain across commands.
  const uint8_t* cpuRead() const {
    if(authority_!=Authority::cpu && authority_!=Authority::both)
      throw std::logic_error("CPU surface not authoritative");
    return borrowed_?borrowed_:bytes_.data();
  }
  uint8_t* cpuWrite() {
    auto p=cpuRead(); authority_=Authority::cpu; return const_cast<uint8_t*>(p);
  }
  void uploaded() {
    if(role_!=Role::synchronized) throw std::logic_error("not synchronized");
    cpuRead(); authority_=Authority::both;
  }
  void gpuWritten() {
    if(role_==Role::cpu) throw std::logic_error("CPU-only surface");
    authority_=Authority::gpu;
  }
  // Called only after an ordered, complete readback into independent memory.
  void readback(const std::vector<uint8_t>& data) {
    if(role_!=Role::synchronized || authority_!=Authority::gpu || data.size()!=bytes_.size())
      throw std::logic_error("invalid readback");
    bytes_=data; authority_=Authority::both;
  }
  // Explicit GPU-to-CPU transition preserves non-picture stride padding.
  void readbackPacked(const std::vector<uint8_t>& data) {
    if(role_!=Role::synchronized || authority_!=Authority::gpu ||
       data.size()!=size_t(w_)*h_) throw std::logic_error("invalid packed readback");
    for(int y=0;y<h_;++y)
      std::memcpy(bytes_.data()+size_t(y)*stride_,data.data()+size_t(y)*w_,w_);
    authority_=Authority::both;
  }
  void invalidateGpu() {
    if(role_==Role::cpu) return;
    authority_=authority_==Authority::both || authority_==Authority::cpu?
      Authority::cpu:Authority::invalid;
    ++generation_;
  }
};
struct SurfaceView {
  std::shared_ptr<SurfaceStorage> storage;
  Rect rect;
  uint64_t generation=0;
  SurfaceView()=default;
  explicit SurfaceView(std::shared_ptr<SurfaceStorage> s):storage(std::move(s)) {
    if(!storage) throw std::invalid_argument("null surface");
    rect=storage->bounds(); generation=storage->generation();
  }
  void validate() const {
    if(!storage || generation!=storage->generation() || !contains(storage->bounds(),rect))
      throw std::logic_error("stale surface view");
  }
  SurfaceView subview(Rect local) const {
    validate();
    if(!contains({0,0,rect.w,rect.h},local)) throw std::out_of_range("view");
    auto v=*this; v.rect={rect.x+local.x,rect.y+local.y,local.w,local.h}; return v;
  }
  const uint8_t* cpuRead() const {
    validate(); return storage->cpuRead()+size_t(rect.y)*storage->stride()+rect.x;
  }
  uint8_t* cpuWrite() const {
    validate(); return storage->cpuWrite()+size_t(rect.y)*storage->stride()+rect.x;
  }
  bool aliases(const SurfaceView& other) const { return storage==other.storage; }
};
enum class Coordinates { parity, fractional16 };
enum class Operation { clear, rectangle, copy, sprite, effect, present, glyph, sampledEffect };
enum class CopyOrder { snapshot, legacyRows };
struct Command {
  Operation op;
  SurfaceView destination;
  SurfaceView source;
  Rect area{}, sourceArea{}, clip{};
  Coordinates coordinates=Coordinates::parity;
  // fractional16: root-local physical pixel origin in signed 16.16;
  // area.w/h retain scaled artwork extent, nativeW/H are physical extents.
  int64_t x16=0,y16=0;
  double nativeW=0,nativeH=0;
  // Native CPU only: explicit view-local signed 16.16 geometry. GPU x16/y16
  // and nativeW/H retain their existing root-local contract.
  bool cpuFractionalGeometry=false;
  int64_t cpuX16=0,cpuY16=0,w16=0,h16=0;
  int texelWidth=0;
  // Optional exact sprite origin in destination-view-local legacy picture
  // pixels (signed 16.16). The parity area remains authoritative for CPU
  // and strict indexed rendering. Only the native adapter consumes this.
  bool logicalSpriteOrigin=false;
  // Ground-lock: the exact camera (picture pixels, signed 16.16) the origin was made
  // relative to. Native projection then rounds the absolute position and the camera
  // once each, so everything drawn with the same camera moves in whole physical pixels.
  bool snapCamera=false;
  int64_t snapX16=0,snapY16=0;
  // Native-only fractional solid rectangle, clipped in picture space.
  bool logicalRectangleOrigin=false;
  int64_t logicalX16=0,logicalY16=0;
  uint64_t asset=0, revision=0, lutRevision=0;
  int mode=0, mirror=0, scale=1, transparent=-1;
  uint64_t sequence=0;
  int rows=0, phase=0, artworkType=0, definitionMirror=0;
  // Signed root byte offset for sprite mode 4 (legacy ordered shadow copy).
  int64_t shadowOffset=0;
  // Preserve the original 2D translation at command emission; a linear
  // offset alone is ambiguous when converting to another row stride.
  bool logicalShadow=false;
  int64_t logicalShadowDx=0,logicalShadowDy=0;
  // Explicit physical source translation for native shadows; never inferred
  // from the legacy linear byte offset.
  bool nativeShadow=false;
  int shadowDx=0,shadowDy=0;
  bool keyedCopy=false;
  // Opt-in reuse of an independent CPU source when exact packed bytes match.
  bool cacheCopySource=false;
  uint8_t color=0;
  CopyOrder copyOrder=CopyOrder::snapshot;
  std::vector<uint8_t> definition, lut;
  // Glyph: tightly packed one-byte coverage per unscaled pixel, independent of ink.
  std::vector<uint8_t> coverage;
  Command(Operation o,SurfaceView d):op(o),destination(d),source(d),clip{0,0,d.rect.w,d.rect.h} {}
};
class Backend {
public:
  virtual ~Backend()=default;
  // Must complete in submission order; async implementations retain resources
  // until their fence completes. No silent fallback for unsupported commands.
  virtual void execute(const Command&)=0;
  virtual bool expandedWorld(const SurfaceView&) const { return false; }
  virtual void worldMargins(const SurfaceView&,int& x,int& y) const { x=y=0; }
  virtual void reflectedNightMask(const SurfaceView&,const SurfaceView&,int,const uint8_t*,bool) { throw std::logic_error("night mask unavailable"); }
  // GPU backends: apply composed night LUTs selected by a per-pixel set map
  // (stock picture pixels, 0 = untouched); table is 256 rows of 256 entries.
  virtual bool nightSetsAvailable(const SurfaceView&) const { return false; }
  virtual void reflectedNightSets(const SurfaceView&,const uint8_t*,int,int,int,const uint8_t*) { throw std::logic_error("night sets unavailable"); }
  virtual SurfaceView cpuPresentationView(const SurfaceView&) { throw std::logic_error("CPU presentation unavailable"); }
  virtual Rect captureBounds(const SurfaceView&) { throw std::logic_error("capture bounds unavailable"); }
  virtual std::vector<uint8_t> capturePhysicalView(const SurfaceView&) { throw std::logic_error("physical capture unavailable"); }
  virtual uint8_t sampleView(const SurfaceView&,int,int) { throw std::logic_error("sample unavailable"); }
  virtual void presentView(const SurfaceView&,const unsigned*,int,int,Rect) {
    throw std::logic_error("backend presentation unavailable");
  }
  // Explicit diagnostic capture, not an implicit CPU ownership transition.
  virtual std::vector<uint8_t> captureView(const SurfaceView&) {
    throw std::logic_error("backend capture unavailable");
  }
};
class Queue {
  std::vector<Command> commands_;
  uint64_t nextSequence_=0;
public:
  void submit(Command c) { c.destination.validate(); c.source.validate(); c.sequence=++nextSequence_; commands_.push_back(std::move(c)); }
  void flush(Backend& backend) {
    // Remove batch before execution: a failed batch must not be replayed.
    auto batch=std::move(commands_); commands_.clear();
    for(const auto& c:batch) { c.destination.validate(); c.source.validate(); backend.execute(c); }
  }
  bool empty() const { return commands_.empty(); }
};
// CPU reference primitives. Legacy Screen coordinate resolution stays outside.
inline void fillRows(uint8_t* dst,int stride,int w,int h,int color) {
  for(int y=0;y<h;++y) std::memset(dst+size_t(y)*stride,color,size_t(w));
}
inline Rect fractionalBounds(const Command& c) {
  constexpr int64_t unit=65536, half=32768;
  constexpr int64_t limit=int64_t(std::numeric_limits<int>::max())*unit;
  if(c.cpuX16 < -limit || c.cpuX16>limit || c.cpuY16 < -limit || c.cpuY16>limit ||
     c.w16<0 || c.h16<0 || c.w16>limit || c.h16>limit ||
     !contains({0,0,c.destination.rect.w,c.destination.rect.h},c.clip))
    throw std::logic_error("invalid fractional geometry");
  auto edge=[unit, half](int64_t v) {
    const int64_t n=v-half;
    return n/unit+(n%unit>0?1:0);
  };
  const int64_t l=std::max<int64_t>(c.clip.x,edge(c.cpuX16));
  const int64_t r=std::min<int64_t>(int64_t(c.clip.x)+c.clip.w,edge(c.cpuX16+c.w16));
  const int64_t t=std::max<int64_t>(c.clip.y,edge(c.cpuY16));
  const int64_t b=std::min<int64_t>(int64_t(c.clip.y)+c.clip.h,edge(c.cpuY16+c.h16));
  if(l>=r || t>=b) return {};
  return {int(l),int(t),int(r-l),int(b-t)};
}
// Reference fractional indexed rasterization. Sample at drawable pixel centers
// using half-open edges; do not blend palette indices. Bounded decode is shared
// with the GPU asset decoder, not with the original integer parity walker.
// Ordered shadow copy. Literal texels and fill runs retain their original
// traversal order, including vertical mirroring. Offset is in root bytes.
// Validate all source spans before changing any destination bytes.
inline void executeFractionalShadow(const Command& c) {
  const auto& d=c.destination;
  if(!c.source.aliases(d) || c.texelWidth<=0 || c.texelWidth>32767 ||
     c.rows<=0 || c.rows>32767 || c.w16<=0 || c.h16<=0 ||
     (c.mirror&~3) || !c.lut.empty())
    throw std::logic_error("invalid fractional shadow");
  d.validate(); c.source.validate();
  const auto visible=fractionalBounds(c);
  if(!visible.w || !visible.h) return;
  ff_gpu::IndexedSprite decoded;
  std::vector<ff_gpu::SpriteRun> runs;
  if(!ff_gpu::decode_sprite(c.definition.data(),c.definition.size(),
      c.texelWidth,c.rows,8u*1024u*1024u,decoded,&runs))
    throw std::logic_error("invalid shadow definition");
  const int64_t stride=d.storage->stride();
  const auto root=d.storage->bounds();
  const int64_t size=stride*root.h;
  if(c.shadowOffset<=-size || c.shadowOffset>=size)
    throw std::logic_error("shadow offset outside root");
  // Ceil the exact rational edge relative to pixel centers; avoid rounding
  // each texel boundary to fixed point before testing coverage.
  auto edge=[](int64_t origin,int64_t extent,int64_t i,int64_t count) {
    const int64_t n=(origin-32768)*count+i*extent;
    const int64_t den=65536*count;
    return n/den+(n%den>0?1:0);
  };
  auto visit=[&](bool write) {
    auto* bytes=write?d.storage->cpuWrite():nullptr;
    for(const auto& run:runs) {
      const int64_t row=(c.mirror&2)?c.rows-1-int64_t(run.row):int64_t(run.row);
      const auto ya=std::max<int64_t>(visible.y,edge(c.cpuY16,c.h16,row,c.rows));
      const auto yb=std::min<int64_t>(int64_t(visible.y)+visible.h,
                                      edge(c.cpuY16,c.h16,row+1,c.rows));
      const int64_t step=run.fill?int64_t(run.count):1;
      for(int64_t i=0;i<int64_t(run.count);i+=step) {
        const int64_t col=int64_t(run.x)+i;
        const auto xa=std::max<int64_t>(visible.x,edge(c.cpuX16,c.w16,col,c.texelWidth));
        const auto xb=std::min<int64_t>(int64_t(visible.x)+visible.w,
                                        edge(c.cpuX16,c.w16,col+step,c.texelWidth));
        if(xa>=xb || ya>=yb) continue;
        for(int64_t y=ya;y<yb;++y) {
          const auto start=(y+d.rect.y)*stride+d.rect.x+xa;
          // Avoid overflow even for malformed offsets on enormous roots.
          if(c.shadowOffset < -start || c.shadowOffset >= size-start)
            throw std::logic_error("shadow source outside root");
          const auto source=start+c.shadowOffset;
          if(xb-xa>size-source || source%stride+xb-xa>root.w)
            throw std::logic_error("shadow source outside picture");
          if(write) for(int64_t x=0;x<xb-xa;++x)
            bytes[start+x]=bytes[source+x];
        }
      }
    }
  };
  visit(false); visit(true);
}
inline void executeFractionalSprite(const Command& c) {
  const auto& d=c.destination;
  d.validate();
  constexpr int64_t unit=65536, half=32768;
  // Restrict geometry to signed 32-bit drawable pixel range. This keeps
  // endpoint and pixel-center arithmetic safe even for offscreen sprites.
  constexpr int64_t limit=int64_t(std::numeric_limits<int>::max())*unit;
  if(c.op!=Operation::sprite || c.coordinates!=Coordinates::fractional16 ||
     c.texelWidth<=0 || c.texelWidth>32767 || c.rows<=0 || c.rows>32767 || c.w16<=0 || c.h16<=0 ||
     c.cpuX16 < -limit || c.cpuX16>limit || c.cpuY16 < -limit || c.cpuY16>limit ||
     c.w16>limit || c.h16>limit || (c.mirror&~3) ||
     c.mode<0 || c.mode>6 || c.mode==4 ||
     c.lut.size()!=size_t(c.mode==2||c.mode==3?256:c.mode==5||c.mode==6?65536:0) ||
     !contains({0,0,d.rect.w,d.rect.h},c.clip))
    throw std::logic_error("invalid fractional sprite");
  const auto bounds=fractionalBounds(c);
  if(!bounds.w || !bounds.h) return;
  const int64_t l=bounds.x,r=int64_t(l)+bounds.w;
  const int64_t top=bounds.y,bottom=int64_t(top)+bounds.h;
  // Bound allocations and source dimensions (legacy signed-short phase bounds).
  constexpr size_t budget=8u*1024u*1024u;
  ff_gpu::IndexedSprite decoded;
  if(c.texelWidth>32767 || c.rows>32767 ||
     !ff_gpu::decode_sprite(c.definition.data(),c.definition.size(),
                            c.texelWidth,c.rows,budget,decoded))
    throw std::logic_error("invalid fractional sprite definition");
  // Max relative center coordinate < INT_MAX*65536; multiplied by 32767
  // fits signed int64. No floating-point rounding at shared tile boundaries.
  auto* dst=d.cpuWrite();
  const int stride=d.storage->stride();
  for(int64_t y=top;y<bottom;++y) {
    int64_t sy=((y*unit+half-c.cpuY16)*c.rows)/c.h16;
    if(c.mirror&2) sy=c.rows-1-sy;
    for(int64_t x=l;x<r;++x) {
      const int64_t sx=((x*unit+half-c.cpuX16)*c.texelWidth)/c.w16;
      const size_t i=2*(size_t(sy)*decoded.width+size_t(sx));
      if(!decoded.pixels[i+1]) continue;
      const uint8_t src=decoded.pixels[i];
      auto& v=dst[size_t(y)*stride+size_t(x)];
      switch(c.mode) {
        case 0: v=src; break;
        case 1: v=c.color; break;
        case 2: v=c.lut[src]; break;
        case 3: v=c.lut[v]; break;
        case 5: v=c.lut[unsigned(src)*256+v]; break;
        case 6: v=c.lut[unsigned(v)*256+src]; break;
      }
    }
  }
}
// Fractional solid and destination-LUT rectangles use identical edge rules
// as sprite quads. Glyph masks use nearest sampling, independently of ink.
inline void executeFractionalPrimitive(const Command& c) {
  const auto& d=c.destination;
  const auto a=fractionalBounds(c);
  if(c.op==Operation::effect && c.lut.size()!=256)
    throw std::logic_error("fractional rectangle LUT size");
  if(c.op==Operation::glyph) {
    if(c.texelWidth<=0 || c.rows<=0 || c.texelWidth>32767 || c.rows>32767 ||
       (c.mirror&~2) || c.w16<=0 || c.h16<=0 ||
       c.coverage.size()!=size_t(c.texelWidth)*c.rows)
      throw std::logic_error("invalid fractional glyph");
  } else if(c.op!=Operation::rectangle && c.op!=Operation::effect)
    throw std::logic_error("unsupported fractional primitive");
  if(!a.w || !a.h) return;
  auto* dst=d.cpuWrite();
  const int stride=d.storage->stride();
  if(c.op==Operation::rectangle) {
    fillRows(dst+size_t(a.y)*stride+a.x,stride,a.w,a.h,c.color);
    return;
  }
  for(int64_t y=a.y;y<int64_t(a.y)+a.h;++y) {
    for(int64_t x=a.x;x<int64_t(a.x)+a.w;++x) {
      auto& v=dst[size_t(y)*stride+size_t(x)];
      if(c.op==Operation::effect) v=c.lut[v];
      else {
        const int64_t sx=((x*65536+32768-c.cpuX16)*c.texelWidth)/c.w16;
        int64_t sy=((y*65536+32768-c.cpuY16)*c.rows)/c.h16;
        if(c.mirror&2) sy=c.rows-1-sy;
        if(c.coverage[size_t(sy)*c.texelWidth+size_t(sx)]) v=c.color;
      }
    }
  }
}
// Fractional copies sample an explicit integer source rectangle. Snapshot
// preserves overlapping copies. Legacy copies snapshot one source row for
// opaque writes, or observe preceding pixel writes for keyed copies.
inline void executeFractionalCopy(const Command& c) {
  const auto a=fractionalBounds(c);
  const auto b=c.sourceArea;
  const auto& s=c.source;
  const auto& d=c.destination;
  if(!contains({0,0,s.rect.w,s.rect.h},b) || b.w<=0 || b.h<=0 ||
     b.w>32767 || b.h>32767)
    throw std::logic_error("unsupported fractional copy");
  if(!a.w || !a.h) return;
  const auto* src=s.cpuRead()+size_t(b.y)*s.storage->stride()+b.x;
  std::vector<uint8_t> snapshot;
  int stride=s.storage->stride();
  const bool alias=s.aliases(d);
  const bool ordered=alias && c.copyOrder==CopyOrder::legacyRows;
  const bool rowSnapshot=ordered && !c.keyedCopy && c.transparent<0;
  std::vector<uint8_t> row;
  if(rowSnapshot) row.resize(b.w);
  if(alias && !ordered) {
    snapshot.resize(size_t(b.w)*b.h);
    for(int y=0;y<b.h;++y)
      std::memcpy(snapshot.data()+size_t(y)*b.w,src+size_t(y)*stride,b.w);
    src=snapshot.data(); stride=b.w;
  }
  auto* dst=d.cpuWrite();
  for(int64_t y=a.y;y<int64_t(a.y)+a.h;++y) {
    const auto sy=((y*65536+32768-c.cpuY16)*b.h)/c.h16;
    const auto* sourceRow=src+size_t(sy)*stride;
    if(rowSnapshot) {
      std::memcpy(row.data(),sourceRow,b.w);
      sourceRow=row.data();
    }
    for(int64_t x=a.x;x<int64_t(a.x)+a.w;++x) {
      const auto sx=((x*65536+32768-c.cpuX16)*b.w)/c.w16;
      const auto v=sourceRow[size_t(sx)];
      if(int(v)!=c.transparent) dst[size_t(y)*d.storage->stride()+size_t(x)]=v;
    }
  }
}
inline void executeFractionalSampledEffect(const Command& c) {
  const auto a=fractionalBounds(c),b=c.sourceArea;
  if(c.lut.size()!=256 || !c.source.aliases(c.destination) ||
     b.w!=1 || b.h!=1 || !contains({0,0,c.source.rect.w,c.source.rect.h},b))
    throw std::logic_error("invalid fractional sampled LUT");
  if(!a.w || !a.h) return;
  const auto value=c.lut[c.source.cpuRead()[size_t(b.y)*c.source.storage->stride()+b.x]];
  auto* dst=c.destination.cpuWrite();
  const int stride=c.destination.storage->stride();
  fillRows(dst+size_t(a.y)*stride+a.x,stride,a.w,a.h,value);
}
class CpuBackend final: public Backend {
  using SpriteExecutor=void(*)(const Command&);
  SpriteExecutor sprite_;
public:
  explicit CpuBackend(SpriteExecutor sprite=nullptr):sprite_(sprite) {}
  void execute(const Command& c) override {
    c.destination.validate(); c.source.validate();
    const auto& d=c.destination; const auto& s=c.source;
    if(c.op==Operation::sprite) {
      if(c.coordinates==Coordinates::fractional16 && c.cpuFractionalGeometry) {
        if(c.mode==4) executeFractionalShadow(c);
        else executeFractionalSprite(c);
        return;
      }
      if(!sprite_) throw std::logic_error("sprite executor unavailable");
      sprite_(c); return;
    }
    if(c.coordinates==Coordinates::fractional16 && c.cpuFractionalGeometry) {
      if(c.op==Operation::copy) executeFractionalCopy(c);
      else if(c.op==Operation::sampledEffect) executeFractionalSampledEffect(c);
      else executeFractionalPrimitive(c);
      return;
    }
    if(c.op==Operation::glyph) {
      const auto a=c.area;
      if(c.coordinates!=Coordinates::parity || c.scale<1 || a.w<=0 || a.h<=0 ||
         a.w%c.scale || a.h%c.scale || (c.mirror&~2) ||
         !contains({0,0,d.rect.w,d.rect.h},a) || !contains(c.clip,a) ||
         c.coverage.size()!=size_t(a.w/c.scale)*(a.h/c.scale))
        throw std::logic_error("invalid glyph command");
      auto* dst=d.cpuWrite();
      const int stride=d.storage->stride(),w=a.w/c.scale,h=a.h/c.scale;
      for(int y=0;y<a.h;++y) for(int x=0;x<a.w;++x) {
        const int row=(c.mirror&2)?h-1-y/c.scale:y/c.scale;
        if(c.coverage[size_t(row)*w+x/c.scale])
          dst[size_t(a.y+y)*stride+a.x+x]=c.color;
      }
      return;
    }
    if(c.op==Operation::present) throw std::logic_error("presentation executor unavailable");
    Rect a=c.op==Operation::clear?Rect{0,0,d.rect.w,d.rect.h}:c.area;
    if(c.coordinates!=Coordinates::parity || !contains({0,0,d.rect.w,d.rect.h},a) ||
       !contains(c.clip,a)) throw std::logic_error("unresolved CPU command");
    if(!a.w || !a.h) return;
    if(c.op==Operation::clear || c.op==Operation::rectangle) {
      auto p=d.storage->cpuWrite()+(d.rect.y+a.y)*size_t(d.storage->stride())+d.rect.x+a.x;
      fillRows(p,d.storage->stride(),a.w,a.h,c.color); return;
    }
    if(c.op==Operation::sampledEffect) {
      const auto b=c.sourceArea;
      if(c.lut.size()!=256 || !s.aliases(d) || b.w!=1 || b.h!=1 ||
         !contains({0,0,s.rect.w,s.rect.h},b))
        throw std::logic_error("invalid sampled LUT command");
      const auto value=c.lut[s.cpuRead()[size_t(b.y)*s.storage->stride()+b.x]];
      auto* dst=d.cpuWrite()+size_t(a.y)*d.storage->stride()+a.x;
      fillRows(dst,d.storage->stride(),a.w,a.h,value);
      return;
    }
    if(c.op==Operation::effect) {
      if(c.lut.size()!=256) throw std::logic_error("rectangle LUT size");
      auto p=d.cpuWrite()+size_t(a.y)*d.storage->stride()+a.x;
      for(int y=0;y<a.h;++y) for(int x=0;x<a.w;++x) {
        auto& v=p[size_t(y)*d.storage->stride()+x]; v=c.lut[v];
      }
      return;
    }
    if(c.op!=Operation::copy) throw std::logic_error("CPU operation not migrated");
    auto b=c.sourceArea;
    if(b.w!=a.w || b.h!=a.h || !contains({0,0,s.rect.w,s.rect.h},b))
      throw std::logic_error("copy bounds");
    if(!a.w || !a.h) return;
    auto src=s.storage->cpuRead()+(s.rect.y+b.y)*size_t(s.storage->stride())+s.rect.x+b.x;
    if(c.copyOrder==CopyOrder::legacyRows) {
      auto dst=d.cpuWrite()+size_t(a.y)*d.storage->stride()+a.x;
      for(int y=0;y<a.h;++y) {
        if(!c.keyedCopy && c.transparent<0) std::memmove(dst,src,size_t(a.w));
        else for(int x=0;x<a.w;++x) if(int(src[x])!=c.transparent) dst[x]=src[x];
        if(y+1<a.h) { src+=s.storage->stride(); dst+=d.storage->stride(); }
      }
      return;
    }
    // Explicit snapshot semantics for the new API.
    std::vector<uint8_t> snapshot(size_t(a.w)*size_t(a.h));
    for(int y=0;y<a.h;++y) std::memcpy(snapshot.data()+size_t(y)*a.w,src+size_t(y)*s.storage->stride(),size_t(a.w));
    auto dst=d.storage->cpuWrite()+(d.rect.y+a.y)*size_t(d.storage->stride())+d.rect.x+a.x;
    for(int y=0;y<a.h;++y) for(int x=0;x<a.w;++x) {
      auto v=snapshot[size_t(y)*a.w+x];
      if(int(v)!=c.transparent) dst[size_t(y)*d.storage->stride()+x]=v;
    }
  }
};
// Engine adapter, implemented in 1sp_render.cpp; delegates to legacy RLE walkers.
void executeLegacySprite(const Command&);
// One explicitly bound visual root per render thread. CPU-only roots keep
// their independent reference path. A failed GPU dispatch never falls back.
class ScopedRenderTarget {
  SurfaceView root_;
  Backend& backend_;
  SurfaceView physical_;
  bool cpuNative_=false;
  inline static ScopedRenderTarget* current_=nullptr;
public:
  enum class Kind { nativeCpu };
  ScopedRenderTarget(SurfaceView root,SurfaceView physical,Backend& backend,Kind):root_(std::move(root)),backend_(backend),physical_(std::move(physical)),cpuNative_(true) {
    root_.validate(); physical_.validate();
    const auto r=root_.storage->bounds(),p=physical_.storage->bounds();
    if(current_ || root_.aliases(physical_) || root_.storage->role()!=Role::cpu || physical_.storage->role()!=Role::cpu || root_.storage->authority()!=Authority::cpu || physical_.storage->authority()!=Authority::cpu || root_.rect.x || root_.rect.y || root_.rect.w!=r.w || root_.rect.h!=r.h || physical_.rect.x || physical_.rect.y || physical_.rect.w!=p.w || physical_.rect.h!=p.h) throw std::logic_error("invalid scoped native CPU target");
    current_=this;
  }
  static void reflectedNightMask(const SurfaceView& view,const SurfaceView& mask,int unit,const uint8_t* lut,bool flipped) {
    if(!expandedWorld(view)) throw std::logic_error("night mask requires expanded world");
    current_->backend_.reflectedNightMask(view,mask,unit,lut,flipped);
  }
  static bool nightSetsAvailable(const SurfaceView& view) {
    return nativeOwns(view) && current_->backend_.nightSetsAvailable(view);
  }
  static void reflectedNightSets(const SurfaceView& view,const uint8_t* sets,int w,int h,int unit,const uint8_t* table) {
    if(!nightSetsAvailable(view)) throw std::logic_error("night sets require expanded GPU world");
    current_->backend_.reflectedNightSets(view,sets,w,h,unit,table);
  }
  static void worldMargins(const SurfaceView& view,int& x,int& y) {
    x=y=0;
    if(expandedWorld(view)) current_->backend_.worldMargins(view,x,y);
  }
  static bool expandedWorld(const SurfaceView& view) {
    return nativeCpuOwns(view) && current_->backend_.expandedWorld(view);
  }
  static bool nativeCpuOwns(const SurfaceView& view) { return current_ && current_->cpuNative_ && view.aliases(current_->root_); }
  ScopedRenderTarget(SurfaceView root,Backend& backend):root_(std::move(root)),backend_(backend) {
    root_.validate();
    const auto bounds=root_.storage->bounds();
    if(current_ || root_.storage->role()==Role::cpu ||
       root_.storage->authority()!=Authority::gpu ||
       root_.rect.x || root_.rect.y || root_.rect.w!=bounds.w || root_.rect.h!=bounds.h)
      throw std::logic_error("invalid scoped GPU render target");
    current_=this;
  }
  // Logical root is a GPU-authoritative token, with no CPU allocation.
  // The supplied backend translates its commands to the physical root.
  ScopedRenderTarget(SurfaceView logical,SurfaceView physical,Backend& backend)
      :ScopedRenderTarget(std::move(logical),backend) {
    try {
      physical.validate();
      const auto bounds=physical.storage->bounds();
      if(root_.aliases(physical)||physical.storage->authority()!=Authority::gpu||
         physical.rect.x||physical.rect.y||physical.rect.w!=bounds.w||
         physical.rect.h!=bounds.h) throw std::logic_error("invalid native physical target");
      physical_=std::move(physical);
    } catch(...) { current_=nullptr; throw; }
  }
  ~ScopedRenderTarget() { current_=nullptr; }
  ScopedRenderTarget(const ScopedRenderTarget&)=delete;
  ScopedRenderTarget& operator=(const ScopedRenderTarget&)=delete;
  // Temporarily substitute a GPU-only logical token while retaining the
  // physical target and backend. No CPU allocation or GPU scene transition.
  class NativeRootScope {
    ScopedRenderTarget* binding_;
    SurfaceView saved_;
  public:
    NativeRootScope(Backend& backend,const SurfaceView& expected,SurfaceView next)
      :binding_(current_) {
      next.validate();
      if(!binding_ || binding_->cpuNative_ || &binding_->backend_!=&backend ||
         !binding_->physical_.storage || !binding_->root_.aliases(expected) ||
         next.aliases(binding_->physical_) || next.aliases(binding_->root_) ||
         next.storage->role()!=Role::visual || next.storage->authority()!=Authority::gpu ||
         next.rect.x||next.rect.y||next.rect.w!=next.storage->bounds().w||
         next.rect.h!=next.storage->bounds().h)
        throw std::logic_error("invalid alternate native root");
      binding_->root_.validate(); binding_->physical_.validate();
      saved_=binding_->root_;
      binding_->root_=std::move(next);
    }
    ~NativeRootScope() { binding_->root_=std::move(saved_); }
    NativeRootScope(const NativeRootScope&)=delete;
    NativeRootScope& operator=(const NativeRootScope&)=delete;
  };
  // A transient GL diagnostic must not resize or seed the persistent scene,
  // even when its destination is a separate CPU-only surface.
  static bool active() { return current_!=nullptr; }
  static bool nativeOwns(const SurfaceView& view) {
    return current_ && !current_->cpuNative_ && current_->physical_.storage && view.aliases(current_->root_);
  }
  static bool owns(const SurfaceView& view) {
    return current_ && view.aliases(current_->root_);
  }
  // Legacy Screen borrows must not bypass an active visual target, even
  // if a synchronized surface has acquired CPU bytes during a handoff.
  // Independent CPU work/collision surfaces retain their original path.
  static const uint8_t* legacyRead(const SurfaceView& view) {
    if(owns(view) || (current_ && current_->physical_.storage &&
                     view.aliases(current_->physical_)))
      throw std::logic_error("raw read of bound visual picture");
    return view.cpuRead();
  }
  static uint8_t* legacyWrite(const SurfaceView& view) {
    if(owns(view) || (current_ && current_->physical_.storage &&
                     view.aliases(current_->physical_)))
      throw std::logic_error("raw write of bound visual picture");
    return view.cpuWrite();
  }
  static uint8_t sample(const SurfaceView& view,int x,int y) {
    view.validate();
    if(!contains({0,0,view.rect.w,view.rect.h},{x,y,1,1}))
      throw std::out_of_range("visual sample");
    if(nativeCpuOwns(view)) {
      current_->root_.validate(); current_->physical_.validate();
      return current_->backend_.sampleView(view,x,y);
    }
    return legacyRead(view)[size_t(y)*view.storage->stride()+x];
  }
  static SurfaceView cpuPresentation(const SurfaceView& view) {
    view.validate();
    if(!nativeCpuOwns(view)) throw std::logic_error("no native CPU presentation target");
    current_->root_.validate(); current_->physical_.validate();
    return current_->backend_.cpuPresentationView(view);
  }
  static Rect physicalCaptureBounds(const SurfaceView& view) {
    view.validate();
    if(nativeCpuOwns(view)) {
      current_->root_.validate(); current_->physical_.validate();
      return current_->backend_.captureBounds(view);
    }
    return {0,0,view.rect.w,view.rect.h};
  }
  static std::vector<uint8_t> capturePhysical(const SurfaceView& view) {
    view.validate();
    if(nativeCpuOwns(view)) {
      current_->root_.validate(); current_->physical_.validate();
      return current_->backend_.capturePhysicalView(view);
    }
    return capture(view);
  }
  static void present(const SurfaceView& view,const unsigned* palette,
                      int out_w,int out_h,Rect dst) {
    view.validate();
    if(!owns(view)) throw std::logic_error("no bound presentation target");
    current_->root_.validate();
    current_->backend_.presentView(view,palette,out_w,out_h,dst);
  }
  static std::vector<uint8_t> capture(const SurfaceView& view) {
    view.validate();
    if(owns(view)) {
      current_->root_.validate();
      return current_->backend_.captureView(view);
    }
    const auto* src=legacyRead(view);
    std::vector<uint8_t> out(size_t(view.rect.w)*view.rect.h);
    for(int y=0;y<view.rect.h;++y)
      std::memcpy(out.data()+size_t(y)*view.rect.w,
                  src+size_t(y)*view.storage->stride(),view.rect.w);
    return out;
  }
  static void execute(const Command& c,Backend& cpu) {
    c.destination.validate(); c.source.validate();
    if(owns(c.destination)) {
      current_->root_.validate();
      if(current_->root_.storage->authority()!=(current_->cpuNative_?Authority::cpu:Authority::gpu))
        throw std::logic_error("bound render target lost GPU authority");
      if(current_->physical_.storage) {
        current_->physical_.validate();
        if(current_->physical_.storage->authority()!=(current_->cpuNative_?Authority::cpu:Authority::gpu))
          throw std::logic_error("native physical target lost GPU authority");
      }
      current_->backend_.execute(c);
    } else {
      if(c.destination.storage->role()==Role::visual ||
         c.destination.storage->authority()==Authority::gpu ||
         owns(c.source) || (current_ && current_->physical_.storage && (c.destination.aliases(current_->physical_) || c.source.aliases(current_->physical_))))
        throw std::logic_error("unbound GPU target or source");
      cpu.execute(c);
    }
  }
};
inline void executeScreenCommand(const Command& c) {
  CpuBackend cpu(executeLegacySprite);
  ScopedRenderTarget::execute(c,cpu);
}
// Transitional per-command GPU transaction; false leaves CPU bytes unchanged.
bool tryGpuSprite(const Command&, bool verify);
} // namespace ff_render
