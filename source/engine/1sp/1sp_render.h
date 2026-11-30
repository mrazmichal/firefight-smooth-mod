#pragma once
// Backend-neutral indexed surfaces. Single render-thread contract.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>
#include <limits>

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
  // Optional exact sprite origin in destination-view-local legacy picture
  // pixels (signed 16.16). The parity area remains authoritative for CPU
  // and strict indexed rendering. Only the native adapter consumes this.
  bool logicalSpriteOrigin=false;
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
class CpuBackend final: public Backend {
  using SpriteExecutor=void(*)(const Command&);
  SpriteExecutor sprite_;
public:
  explicit CpuBackend(SpriteExecutor sprite=nullptr):sprite_(sprite) {}
  void execute(const Command& c) override {
    c.destination.validate(); c.source.validate();
    const auto& d=c.destination; const auto& s=c.source;
    if(c.op==Operation::sprite) {
      if(!sprite_) throw std::logic_error("sprite executor unavailable");
      sprite_(c); return;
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
  inline static ScopedRenderTarget* current_=nullptr;
public:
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
      if(!binding_ || &binding_->backend_!=&backend ||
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
    return current_ && current_->physical_.storage && view.aliases(current_->root_);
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
      throw std::logic_error("raw read of bound GPU picture");
    return view.cpuRead();
  }
  static uint8_t* legacyWrite(const SurfaceView& view) {
    if(owns(view) || (current_ && current_->physical_.storage &&
                     view.aliases(current_->physical_)))
      throw std::logic_error("raw write of bound GPU picture");
    return view.cpuWrite();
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
    const auto* src=view.cpuRead();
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
      if(current_->root_.storage->authority()!=Authority::gpu)
        throw std::logic_error("bound render target lost GPU authority");
      if(current_->physical_.storage) {
        current_->physical_.validate();
        if(current_->physical_.storage->authority()!=Authority::gpu)
          throw std::logic_error("native physical target lost GPU authority");
      }
      current_->backend_.execute(c);
    } else {
      if(c.destination.storage->role()==Role::visual ||
         c.destination.storage->authority()==Authority::gpu ||
         owns(c.source))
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
