#pragma once
// Backend-neutral indexed surfaces. Single render-thread contract.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <utility>
#include <stdexcept>
#include <vector>
#include <limits>
#include "1sp_gpu_rle.h"
#include "1sp_lut.h"

namespace ff_render {
enum class Role { cpu, gpu };
struct Rect { int x=0,y=0,w=0,h=0; };
inline bool contains(Rect a, Rect b) {
  return b.x>=a.x && b.y>=a.y && b.w>=0 && b.h>=0 &&
    int64_t(b.x)+b.w<=int64_t(a.x)+a.w &&
    int64_t(b.y)+b.h<=int64_t(a.y)+a.h;
}
class SurfaceStorage {
  int w_,h_,stride_;
  Role role_;
  bool live_;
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
    live_(role==Role::cpu),
    bytes_(role==Role::gpu?0:size(w,h,stride)) { size(w,h,stride); }
  // Transitional wrapper: external owner must invalidate before freeing memory.
  SurfaceStorage(uint8_t* memory,int w,int h,int stride):
    w_(w),h_(h),stride_(stride),role_(Role::cpu),live_(true),borrowed_(memory) {
    size(w,h,stride);
    if(!memory) throw std::invalid_argument("null external surface");
  }
  void invalidateExternal() {
    if(!borrowed_) return;
    borrowed_=nullptr; live_=false; ++generation_;
  }
  bool wraps(const uint8_t* memory,int w,int h,int stride) const {
    return borrowed_ && borrowed_==memory && w_==w && h_==h && stride_==stride;
  }
  SurfaceStorage(const SurfaceStorage&)=delete;
  SurfaceStorage& operator=(const SurfaceStorage&)=delete;
  Rect bounds() const { return {0,0,w_,h_}; }
  int stride() const { return stride_; }
  Role role() const { return role_; }
  // A CPU surface is live while its bytes are usable; a visual surface
  // while a GPU pass owns it.
  bool valid() const { return live_; }
  bool gpuOwned() const { return role_==Role::gpu && live_; }
  uint64_t generation() const { return generation_; }
  // Pointers are immediate-use borrows only; never retain across commands.
  const uint8_t* cpuRead() const {
    if(role_!=Role::cpu || !live_)
      throw std::logic_error("CPU surface not authoritative");
    return borrowed_?borrowed_:bytes_.data();
  }
  uint8_t* cpuWrite() { return const_cast<uint8_t*>(cpuRead()); }
  void gpuWritten() {
    if(role_==Role::cpu) throw std::logic_error("CPU-only surface");
    live_=true;
  }
  void invalidateGpu() {
    if(role_==Role::cpu) return;
    live_=false;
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
enum class Coordinates { legacy, exact16 };
enum class Operation { clear, rectangle, copy, sprite, effect, present, glyph, sampledEffect };
enum class CopyOrder { snapshot, legacyRows };
struct Command {
  Operation op;
  SurfaceView destination;
  SurfaceView source;
  Rect area{}, sourceArea{}, clip{};
  Coordinates coordinates=Coordinates::legacy;
  // fractional16: root-local drawable pixel origin in signed 16.16;
  // area.w/h retain scaled artwork extent, drawW/H are drawable extents.
  int64_t x16=0,y16=0;
  double drawW=0,drawH=0;
  // Optional exact sprite or rectangle origin in destination-view-local
  // legacy picture pixels (signed 16.16). The operation identifies its use.
  bool exactOrigin=false;
  // Ground-lock: the exact camera (picture pixels, signed 16.16) the origin was made
  // relative to. Scene projection then rounds the absolute position and the camera
  // once each, so everything drawn with the same camera moves in whole drawable pixels.
  std::optional<std::pair<int64_t,int64_t>> groundLock;
  int64_t exactX16=0,exactY16=0;
  // Trimmed sprite origin relative to its untrimmed world anchor, in picture pixels.
  // At half-art resolution this may project to a half scene pixel.
  int spriteCropX=0,spriteCropY=0;
  uint64_t asset=0, revision=0;
  int mode=0, mirror=0, scale=1, transparent=-1;
  int rows=0, phase=0, artworkType=0, definitionMirror=0;
  // Preserve the original 2D translation at command emission; a linear
  // offset alone is ambiguous when converting to another row stride.
  bool legacyShadow=false;
  int64_t legacyShadowDx=0,legacyShadowDy=0;
  // Explicit drawable source translation for scene shadows.
  bool shadowDrawable=false;
  int shadowDx=0,shadowDy=0;
  bool keyedCopy=false;
  // Opt-in reuse of an independent CPU source when exact packed bytes match.
  bool cacheCopySource=false;
  uint8_t color=0;
  CopyOrder copyOrder=CopyOrder::snapshot;
  std::vector<uint8_t> definition, lut; // anonymous/diagnostic and legacy CPU payload
  // Immediate RGB submissions only. The caller owns these immutable bytes
  // until executeScreenCommand returns; neither projection nor atlas retains
  // the pointer. Owned vectors remain the default for all other commands.
  const uint8_t* borrowedDefinition=nullptr;
  size_t borrowedDefinitionSize=0;
  const uint8_t* definitionData() const { return borrowedDefinition?borrowedDefinition:definition.data(); }
  size_t definitionSize() const { return borrowedDefinition?borrowedDefinitionSize:definition.size(); }
  // Immutable built-in glyph pixels, already packed as index/coverage pairs.
  const uint8_t* packedGlyph=nullptr;
  size_t packedGlyphSize=0;
  // True-color effects are independent of indexed table storage/versioning.
  RgbEffect rgbEffect{};
  LutHandle lutResource;
  std::size_t lutSize() const { return lutResource?lutResource->bytes.size():lut.size(); }
  bool hasRgbEffect() const { return rgbEffect.kind!=RgbEffectKind::unknown; }
  const uint8_t* lutData() const {
    return lutResource?lutResource->bytes.data():(lut.empty()?nullptr:lut.data());
  }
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
    if(c.borrowedDefinition || c.packedGlyph)
      throw std::logic_error("RGB immediate payload on CPU backend");
    c.destination.validate(); c.source.validate();
    const auto& d=c.destination; const auto& s=c.source;
    if(c.op==Operation::sprite) {
      if(!sprite_) throw std::logic_error("sprite executor unavailable");
      sprite_(c); return;
    }
    if(c.op==Operation::glyph) {
      const auto a=c.area;
      if(c.coordinates!=Coordinates::legacy || c.scale<1 || a.w<=0 || a.h<=0 ||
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
    if(c.coordinates!=Coordinates::legacy || !contains({0,0,d.rect.w,d.rect.h},a) ||
       !contains(c.clip,a)) throw std::logic_error("unresolved CPU command");
    if(!a.w || !a.h) return;
    if(c.op==Operation::clear || c.op==Operation::rectangle) {
      auto p=d.storage->cpuWrite()+(d.rect.y+a.y)*size_t(d.storage->stride())+d.rect.x+a.x;
      fillRows(p,d.storage->stride(),a.w,a.h,c.color); return;
    }
    if(c.op==Operation::sampledEffect) {
      const auto b=c.sourceArea;
      if(c.lutSize()!=256 || !s.aliases(d) || b.w!=1 || b.h!=1 ||
         !contains({0,0,s.rect.w,s.rect.h},b))
        throw std::logic_error("invalid sampled LUT command");
      const auto value=c.lutData()[s.cpuRead()[size_t(b.y)*s.storage->stride()+b.x]];
      auto* dst=d.cpuWrite()+size_t(a.y)*d.storage->stride()+a.x;
      fillRows(dst,d.storage->stride(),a.w,a.h,value);
      return;
    }
    if(c.op==Operation::effect) {
      if(c.lutSize()!=256) throw std::logic_error("rectangle LUT size");
      auto p=d.cpuWrite()+size_t(a.y)*d.storage->stride()+a.x;
      for(int y=0;y<a.h;++y) for(int x=0;x<a.w;++x) {
        auto& v=p[size_t(y)*d.storage->stride()+x]; v=c.lutData()[v];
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
  SurfaceView drawable_;
  inline static ScopedRenderTarget* current_=nullptr;
public:
  ScopedRenderTarget(SurfaceView root,Backend& backend):root_(std::move(root)),backend_(backend) {
    root_.validate();
    const auto bounds=root_.storage->bounds();
    if(current_ || root_.storage->role()==Role::cpu ||
       !root_.storage->gpuOwned() ||
       root_.rect.x || root_.rect.y || root_.rect.w!=bounds.w || root_.rect.h!=bounds.h)
      throw std::logic_error("invalid scoped GPU render target");
    current_=this;
  }
  // Logical root is a GPU-authoritative token, with no CPU allocation.
  // The supplied backend translates its commands to the drawable root.
  ScopedRenderTarget(SurfaceView logical,SurfaceView drawable,Backend& backend)
      :ScopedRenderTarget(std::move(logical),backend) {
    try {
      drawable.validate();
      const auto bounds=drawable.storage->bounds();
      if(root_.aliases(drawable)||!drawable.storage->gpuOwned()||
         drawable.rect.x||drawable.rect.y||drawable.rect.w!=bounds.w||
         drawable.rect.h!=bounds.h) throw std::logic_error("invalid scene drawable target");
      drawable_=std::move(drawable);
    } catch(...) { current_=nullptr; throw; }
  }
  ~ScopedRenderTarget() { current_=nullptr; }
  ScopedRenderTarget(const ScopedRenderTarget&)=delete;
  ScopedRenderTarget& operator=(const ScopedRenderTarget&)=delete;
  // A transient GL diagnostic must not resize or seed the persistent scene,
  // even when its destination is a separate CPU-only surface.
  static bool active() { return current_!=nullptr; }
  static bool sceneOwns(const SurfaceView& view) {
    return current_ && current_->drawable_.storage && view.aliases(current_->root_);
  }
  static bool gpuOwns(const SurfaceView& view) {
    return current_ && view.aliases(current_->root_);
  }
  // Legacy Screen borrows must not bypass an active visual target.
  // Independent CPU work/collision surfaces retain their original path.
  static const uint8_t* legacyRead(const SurfaceView& view) {
    if(gpuOwns(view) || (current_ && current_->drawable_.storage &&
                     view.aliases(current_->drawable_)))
      throw std::logic_error("raw read of bound visual picture");
    return view.cpuRead();
  }
  static uint8_t* legacyWrite(const SurfaceView& view) {
    if(gpuOwns(view) || (current_ && current_->drawable_.storage &&
                     view.aliases(current_->drawable_)))
      throw std::logic_error("raw write of bound visual picture");
    return view.cpuWrite();
  }
  static uint8_t sample(const SurfaceView& view,int x,int y) {
    view.validate();
    if(!contains({0,0,view.rect.w,view.rect.h},{x,y,1,1}))
      throw std::out_of_range("visual sample");
    return legacyRead(view)[size_t(y)*view.storage->stride()+x];
  }
  static void present(const SurfaceView& view,const unsigned* palette,
                      int out_w,int out_h,Rect dst) {
    view.validate();
    if(!gpuOwns(view)) throw std::logic_error("no bound presentation target");
    current_->root_.validate();
    current_->backend_.presentView(view,palette,out_w,out_h,dst);
  }
  // Scene capture returns drawable pixels, which can differ from the logical root size.
  static Rect captureBounds(const SurfaceView& view) {
    view.validate();
    if(sceneOwns(view)) {
      current_->drawable_.validate();
      return current_->drawable_.rect;
    }
    return {0,0,view.rect.w,view.rect.h};
  }
  static std::vector<uint8_t> capture(const SurfaceView& view) {
    view.validate();
    if(gpuOwns(view)) {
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
    if(gpuOwns(c.destination)) {
      current_->root_.validate();
      if(!current_->root_.storage->gpuOwned())
        throw std::logic_error("bound render target lost GPU ownership");
      if(current_->drawable_.storage) {
        current_->drawable_.validate();
        if(!current_->drawable_.storage->gpuOwned())
          throw std::logic_error("scene drawable target lost GPU ownership");
      }
      current_->backend_.execute(c);
    } else {
      if(c.destination.storage->role()==Role::gpu ||
         c.destination.storage->gpuOwned() ||
         gpuOwns(c.source) || (current_ && current_->drawable_.storage && (c.destination.aliases(current_->drawable_) || c.source.aliases(current_->drawable_))))
        throw std::logic_error("unbound GPU target or source");
      cpu.execute(c);
    }
  }
};
inline void executeScreenCommand(const Command& c) {
  CpuBackend cpu(executeLegacySprite);
  ScopedRenderTarget::execute(c,cpu);
}
} // namespace ff_render
