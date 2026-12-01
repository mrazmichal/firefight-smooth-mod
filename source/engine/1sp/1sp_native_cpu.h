#pragma once
#include "1sp_render.h"
#include "1sp_viewport.h"
#include "1sp_visual_phase.h"

namespace ff_render {
// Own a physical indexed CPU surface, separate from legacy Screen storage.
// Commands use picture coordinates; the native target projects them once.
// Bind explicitly through ScopedRenderTarget::Kind::nativeCpu. Live frame
// ownership still requires migration of direct Screen reads and writes.
class NativeCpuTarget final: public Backend {
  SurfaceView picture_,root_;
  CpuBackend backend_;
  ZoomExtent worldZoom_{};
  bool worldPass_=false, worldScope_=false, halfHud_=false;
  static int edgePixel(int64_t fixed) {
    const int64_t n=fixed-32768;
    return int(n/65536+(n%65536>0?1:0));
  }
  NativeQuad project(int64_t x,int64_t y,int64_t w,int64_t h) const {
    if(!worldPass_) return project_quad(x,y,w,h,picture_.rect.w,picture_.rect.h,root_.rect.w,root_.rect.h);
    const auto l=project_zoom_edge(x,picture_.rect.w,worldZoom_.width,root_.rect.w);
    const auto t=project_zoom_edge(y,picture_.rect.h,worldZoom_.height,root_.rect.h);
    return {l,t,project_zoom_edge(x+w,picture_.rect.w,worldZoom_.width,root_.rect.w)-l,
                project_zoom_edge(y+h,picture_.rect.h,worldZoom_.height,root_.rect.h)-t};
  }
  Rect mapRect(Rect r) const {
    const auto q=project(int64_t(r.x)*65536,int64_t(r.y)*65536,
                         int64_t(r.w)*65536,int64_t(r.h)*65536);
    const int l=edgePixel(q.x),t=edgePixel(q.y);
    return {l,t,edgePixel(q.x+q.w)-l,edgePixel(q.y+q.h)-t};
  }
public:
  NativeCpuTarget(SurfaceView picture,int drawable_w,int drawable_h):picture_(std::move(picture)) {
    picture_.validate();
    constexpr size_t budget=32u*1024u*1024u;
    const auto p=picture_.rect,b=picture_.storage->bounds();
    if(p.x || p.y || p.w!=b.w || p.h!=b.h || p.w<=0 || p.h<=0 ||
       p.w>32767 || p.h>32767 || drawable_w<=0 || drawable_h<=0 ||
       drawable_w>32767 || drawable_h>32767 ||
       size_t(drawable_w)>budget/size_t(drawable_h) ||
       picture_.storage->role()!=Role::cpu)
      throw std::invalid_argument("native CPU target dimensions or picture root");
    root_=SurfaceView(std::make_shared<SurfaceStorage>(drawable_w,drawable_h,drawable_w));
  }
  // A world pass changes command geometry only. Its lifetime must end before HUD,
  // capture or presentation. No allocation or resampling of the physical target.
  class WorldPass {
    NativeCpuTarget& target_;
  public:
    explicit WorldPass(NativeCpuTarget& target,int percent):target_(target) {
      if(target_.worldScope_ || target_.halfHud_) throw std::logic_error("nested native world pass");
      const auto z=zoom_extent(target_.picture_.rect.w,target_.picture_.rect.h,percent);
      if(!z.valid()) throw std::invalid_argument("invalid native zoom extent");
      target_.worldScope_=true;
      target_.worldZoom_=z;
      target_.worldPass_=z.percent!=100;
    }
    WorldPass(const WorldPass&)=delete;
    WorldPass& operator=(const WorldPass&)=delete;
    ~WorldPass() { target_.worldPass_=false; target_.worldScope_=false; }
  };
  void beginHalfHud(const SurfaceView& v) override {
    v.validate();
    if(halfHud_||worldScope_||!v.aliases(picture_)||v.rect.x||v.rect.y||
       v.rect.w!=picture_.rect.w||v.rect.h!=picture_.rect.h)
      throw std::logic_error("invalid native half HUD scope");
    halfHud_=true;
  }
  void endHalfHud() noexcept override { halfHud_=false; }
  void worldMargins(const SurfaceView& v,int& x,int& y) const override {
    x=y=0;
    if(expandedWorld(v)) { x=(worldZoom_.width-picture_.rect.w+1)/2; y=(worldZoom_.height-picture_.rect.h+1)/2; }
  }
  bool expandedWorld(const SurfaceView& v) const override {
    return worldPass_ && v.aliases(picture_) && v.rect.x==0 && v.rect.y==0 &&
           v.rect.w==picture_.rect.w && v.rect.h==picture_.rect.h;
  }
  void reflectedNightMask(const SurfaceView& view,const SurfaceView& mask,int unit,const uint8_t* lut,bool flipped) override {
    mask.validate();
    if(!expandedWorld(view)||!lut||unit<=0||mask.rect.w/unit<5||mask.rect.h/unit<5||
       mask.rect.w%unit||mask.rect.h%unit||mask.aliases(picture_)||mask.aliases(root_)||
       mask.rect.w>picture_.rect.w||mask.rect.h>picture_.rect.h)
      throw std::logic_error("invalid reflected night mask");
    // Sample the stock mask at physical pixel centers, reflecting its edge pattern
    // in logical units. The mask was rasterized with the same vertical orientation.
    const auto map=[](int pixel,int output,int expanded,int stock,int unit) {
      int64_t fixed=(int64_t(2)*pixel+1)*expanded*32768/output-int64_t(expanded-stock)*32768;
      int p=int(fixed>=0?fixed/65536:-((-fixed+65535)/65536));
      if(p>=0&&p<stock) return p;
      const bool low=p<0;
      const int d=low?-1-p:p-stock;
      const int j=night_edge_column(d/unit);
      const int sub=((p%unit)+unit)%unit;
      return (low?j*unit:stock-(j+1)*unit)+sub;
    };
    (void)flipped; // symmetric extension of an already vertically oriented mask
    std::vector<int> xs(root_.rect.w),ys(root_.rect.h);
    for(int x=0;x<root_.rect.w;++x) xs[x]=map(x,root_.rect.w,worldZoom_.width,mask.rect.w,unit);
    for(int y=0;y<root_.rect.h;++y) ys[y]=map(y,root_.rect.h,worldZoom_.height,mask.rect.h,unit);
    const auto* src=mask.cpuRead();
    auto* dst=root_.cpuWrite();
    for(int y=0;y<root_.rect.h;++y)
      for(int x=0;x<root_.rect.w;++x)
        if(src[size_t(ys[y])*mask.storage->stride()+xs[x]]) {
          auto& c=dst[size_t(y)*root_.storage->stride()+x];
          c=lut[c];
        }
  }
  const SurfaceView& view() const { return root_; }
  const SurfaceView& pictureView() const { return picture_; }
  SurfaceView cpuPresentationView(const SurfaceView& view) override {
    picture_.validate(); view.validate();
    if(!view.aliases(picture_) || view.rect.x || view.rect.y ||
       view.rect.w!=picture_.rect.w || view.rect.h!=picture_.rect.h)
      throw std::logic_error("native presentation requires picture root");
    return root_;
  }
  Rect captureBounds(const SurfaceView& view) override {
    picture_.validate(); view.validate();
    if(!view.aliases(picture_)) throw std::logic_error("invalid native capture view");
    if(worldPass_) throw std::logic_error("capture during zoom world pass");
    const auto r=mapRect(view.rect);
    return {0,0,r.w,r.h};
  }
  std::vector<uint8_t> capturePhysicalView(const SurfaceView& view) override {
    const auto bounds=captureBounds(view);
    const auto r=mapRect(view.rect);
    std::vector<uint8_t> pixels(size_t(bounds.w)*bounds.h);
    if(!bounds.w || !bounds.h) return pixels;
    const auto* src=root_.cpuRead()+size_t(r.y)*root_.storage->stride()+r.x;
    for(int y=0;y<bounds.h;++y)
      std::memcpy(pixels.data()+size_t(y)*bounds.w,
                  src+size_t(y)*root_.storage->stride(),bounds.w);
    return pixels;
  }
  uint8_t sampleView(const SurfaceView& view,int x,int y) override {
    picture_.validate(); view.validate();
    if(!view.aliases(picture_) || !contains({0,0,view.rect.w,view.rect.h},{x,y,1,1}))
      throw std::logic_error("invalid native point sample");
    const auto p=project((int64_t(view.rect.x)+x)*65536+32768,
                         (int64_t(view.rect.y)+y)*65536+32768,0,0);
    if(p.x<0 || p.y<0 || p.x>=int64_t(root_.rect.w)*65536 || p.y>=int64_t(root_.rect.h)*65536) throw std::out_of_range("native sample outside physical target");
    return root_.cpuRead()[size_t(p.y/65536)*root_.storage->stride()+size_t(p.x/65536)];
  }
  // Existing Screen::capture and diagnostic consumers expect picture-sized
  // tightly packed rows. Resolve from the authoritative native surface,
  // never from stale legacy storage. Full physical captures use view().
  std::vector<uint8_t> captureView(const SurfaceView& view) override {
    picture_.validate(); view.validate();
    if(!view.aliases(picture_) || !contains(picture_.rect,view.rect))
      throw std::logic_error("invalid native capture view");
    if(worldPass_) throw std::logic_error("capture during zoom world pass");
    std::vector<uint8_t> out(size_t(view.rect.w)*view.rect.h);
    const auto* pixels=root_.cpuRead();
    const int stride=root_.storage->stride();
    std::vector<int> columns(view.rect.w);
    for(int x=0;x<view.rect.w;++x)
      columns[x]=int(project_edge((int64_t(view.rect.x)+x)*65536+32768,
                                   picture_.rect.w,root_.rect.w)/65536);
    for(int y=0;y<view.rect.h;++y) {
      const int sy=int(project_edge((int64_t(view.rect.y)+y)*65536+32768,
                                    picture_.rect.h,root_.rect.h)/65536);
      for(int x=0;x<view.rect.w;++x)
        out[size_t(y)*view.rect.w+x]=pixels[size_t(sy)*stride+columns[x]];
    }
    return out;
  }
  void execute(const Command& input) override {
    picture_.validate();
    input.destination.validate();
    input.source.validate();
    const auto v=input.destination.rect;
    if(!input.destination.aliases(picture_) ||
       !contains(picture_.rect,v) ||
       !contains({0,0,v.w,v.h},input.clip))
      throw std::logic_error("invalid native picture view");
    if(input.op!=Operation::clear && input.op!=Operation::sprite &&
       input.op!=Operation::rectangle && input.op!=Operation::effect &&
       input.op!=Operation::glyph && input.op!=Operation::copy &&
       input.op!=Operation::sampledEffect)
      throw std::logic_error("native CPU operation not migrated");
    if(input.op==Operation::sprite && input.mode==4 &&
       (!input.logicalShadow || !input.source.aliases(picture_)))
      throw std::logic_error("native shadow requires explicit picture displacement");
    Command c=input;
    c.destination=root_; c.source=root_;
    c.clip=mapRect({v.x+input.clip.x,v.y+input.clip.y,input.clip.w,input.clip.h});
    // Only an unclipped root command owns the full expanded world viewport.
    // Nested views and explicit clips retain their projected local boundaries.
    const bool fullWorld=worldPass_ && v.x==0 && v.y==0 &&
      v.w==picture_.rect.w && v.h==picture_.rect.h &&
      input.clip.x==0 && input.clip.y==0 && input.clip.w==v.w && input.clip.h==v.h;
    if(fullWorld) c.clip=root_.rect;
    if(fullWorld && input.op==Operation::clear) {
      c.op=Operation::rectangle;
      c.coordinates=Coordinates::parity;
      c.area=root_.rect;
      backend_.execute(c);
      return;
    }
    const auto a=input.op==Operation::clear?Rect{0,0,v.w,v.h}:input.area;
    if(input.coordinates==Coordinates::parity || input.op==Operation::clear) {
      if(a.w<0 || a.h<0) throw std::logic_error("invalid picture extent");
      c.cpuX16=int64_t(a.x)*65536; c.cpuY16=int64_t(a.y)*65536;
      c.w16=int64_t(a.w)*65536; c.h16=int64_t(a.h)*65536;
      if(c.op==Operation::sprite || c.op==Operation::glyph) {
        if(c.scale<=0 || a.w%c.scale || a.h%c.scale)
          throw std::logic_error("invalid picture texel dimensions");
        c.texelWidth=a.w/c.scale;
        if(c.op==Operation::glyph) c.rows=a.h/c.scale;
        else if(c.rows!=a.h/c.scale) throw std::logic_error("invalid picture sprite rows");
      }
    }
    if(input.coordinates==Coordinates::fractional16 && !input.cpuFractionalGeometry && input.op!=Operation::clear) throw std::logic_error("GPU fractional geometry is not CPU geometry");
    constexpr int64_t limit=int64_t(2147483647)*65536;
    if(c.cpuX16 < -limit || c.cpuX16>limit || c.cpuY16 < -limit || c.cpuY16>limit ||
       c.w16<0 || c.w16>limit || c.h16<0 || c.h16>limit)
      throw std::logic_error("invalid picture geometry");
    if(halfHud_) {
      if(v.x||v.y||v.w!=picture_.rect.w||v.h!=picture_.rect.h ||
         input.op==Operation::clear || input.op==Operation::copy ||
         input.op==Operation::sampledEffect || (input.op==Operation::sprite && input.mode==4))
        throw std::logic_error("unsupported half HUD command");
      const int64_t middle=int64_t(picture_.rect.h)*32768;
      const bool bottom=c.cpuY16>=middle;
      if(!bottom && c.cpuY16+c.h16>middle)
        throw std::logic_error("HUD primitive crosses vertical anchor");
      const auto right=half_hud_x(c.cpuX16+c.w16,picture_.rect.w);
      const auto lower=half_hud_y(c.cpuY16+c.h16,picture_.rect.h,bottom);
      c.cpuX16=half_hud_x(c.cpuX16,picture_.rect.w);
      c.cpuY16=half_hud_y(c.cpuY16,picture_.rect.h,bottom);
      c.w16=right-c.cpuX16; c.h16=lower-c.cpuY16;
      if(input.clip.x||input.clip.y||input.clip.w!=v.w||input.clip.h!=v.h)
        throw std::logic_error("explicit half HUD clip unsupported");
    }
    const auto q=project(c.cpuX16+int64_t(v.x)*65536,c.cpuY16+int64_t(v.y)*65536,c.w16,c.h16);
    c.cpuX16=q.x; c.cpuY16=q.y; c.w16=q.w; c.h16=q.h;
    c.coordinates=Coordinates::fractional16; c.cpuFractionalGeometry=true;
    if(input.op==Operation::sprite && input.mode==4) {
      if(int64_t(input.logicalShadowDx)<-picture_.rect.w ||
         int64_t(input.logicalShadowDx)>picture_.rect.w ||
         int64_t(input.logicalShadowDy)<-picture_.rect.h ||
         int64_t(input.logicalShadowDy)>picture_.rect.h)
        throw std::logic_error("native shadow displacement outside picture");
      // Nearest physical pixel displacement, symmetric around zero.
      // The ordered backend reads native pixels, never the legacy picture.
      auto nearest=[](int64_t fixed) {
        return fixed>=0?(fixed+32768)/65536:-((-fixed+32768)/65536);
      };
      const auto dx=nearest(project_edge(int64_t(input.logicalShadowDx)*65536,
                                          worldPass_?worldZoom_.width:picture_.rect.w,root_.rect.w));
      const auto dy=nearest(project_edge(int64_t(input.logicalShadowDy)*65536,
                                          worldPass_?worldZoom_.height:picture_.rect.h,root_.rect.h));
      c.shadowOffset=dy*root_.storage->stride()+dx;
    }
    if(input.op==Operation::copy || input.op==Operation::sampledEffect) {
      const auto b=input.sourceArea,sv=input.source.rect;
      if(!contains({0,0,sv.w,sv.h},b) || b.w<=0 || b.h<=0)
        throw std::logic_error("invalid native source");
      if(input.source.aliases(picture_)) {
        const auto mapped=mapRect({sv.x+b.x,sv.y+b.y,b.w,b.h});
        c.sourceArea=mapped;
        if(input.op==Operation::sampledEffect) {
          if(b.w!=1 || b.h!=1) throw std::logic_error("invalid native sample");
          // Pick the physical pixel containing the projected source center.
          const auto center=project((int64_t(sv.x)+b.x)*65536+32768,
                                    (int64_t(sv.y)+b.y)*65536+32768,0,0);
          c.sourceArea={int(center.x/65536),int(center.y/65536),1,1};
        } else if(!mapped.w || !mapped.h) {
          // A subpixel source may have no physical coverage when downscaled.
          // Do not invent source indices from a neighboring region.
          const auto visible=fractionalBounds(c);
          if(!visible.w || !visible.h) return;
          throw std::logic_error("native copy source has no physical coverage");
        }
      } else {
        if(input.op==Operation::sampledEffect || input.source.storage->role()!=Role::cpu)
          throw std::logic_error("invalid external native source");
        c.source=input.source; c.sourceArea=b;
      }
    }
    if(c.op==Operation::clear) c.op=Operation::rectangle;
    if(!c.w16 || !c.h16 || !c.clip.w || !c.clip.h) return;
    backend_.execute(c);
  }
};

// Mode-local allocation and frame-scoped binding. A changed drawable or
// picture identity requires a complete redraw; never resample stale indices.
// The caller supplies the physical picture viewport (excluding letterbox).
class NativeCpuSession {
  std::unique_ptr<NativeCpuTarget> target_;
  std::unique_ptr<ScopedRenderTarget> binding_;
  bool completed_=false;
  std::unique_ptr<NativeCpuTarget::WorldPass> world_;
public:
  NativeCpuSession()=default;
  NativeCpuSession(const NativeCpuSession&)=delete;
  NativeCpuSession& operator=(const NativeCpuSession&)=delete;
  // Zero-sized drawables suspend acquisition while retaining the last target.
  // Return true when a fresh target was allocated and requires full redraw.
  bool prepare(const SurfaceView& picture,int w,int h) {
    if(ScopedRenderTarget::active())
      throw std::logic_error("cannot prepare native target during a render scope");
    picture.validate();
    if(w<0 || h<0) throw std::invalid_argument("negative drawable size");
    if(!w || !h) return false;
    if(target_) {
      const auto& old=target_->pictureView();
      if(old.aliases(picture) && old.generation==picture.generation &&
         old.rect.x==picture.rect.x && old.rect.y==picture.rect.y &&
         old.rect.w==picture.rect.w && old.rect.h==picture.rect.h &&
         target_->view().rect.w==w && target_->view().rect.h==h)
        return false;
    }
    // Construct first: a failed allocation leaves the previous target intact.
    auto replacement=std::make_unique<NativeCpuTarget>(picture,w,h);
    target_=std::move(replacement);
    completed_=false;
    return true;
  }
  bool beginFrame(const SurfaceView& picture,int w,int h,uint8_t clearIndex=0) {
    if(ScopedRenderTarget::active())
      throw std::logic_error("nested native frame");
    // A new frame attempt supersedes the previous submission even if allocation fails.
    invalidateCompleted();
    prepare(picture,w,h);
    // A suspended acquisition lets the caller draw into the legacy picture.
    // Retain the allocation, but never restore a preceding native frame.
    if(!w || !h) { invalidateCompleted(); return false; }
    auto binding=std::make_unique<ScopedRenderTarget>(
      picture,target_->view(),*target_,ScopedRenderTarget::Kind::nativeCpu);
    // A mission frame is a fresh composition, even at unchanged dimensions.
    // Clear the physical target, never the logical CPU picture or collision data.
    const auto& physical=target_->view();
    std::memset(physical.cpuWrite(),clearIndex,size_t(physical.rect.w)*physical.rect.h);
    binding_=std::move(binding);
    completed_=false;
    return true;
  }
  bool beginWorld(const SurfaceView& picture,int percent) {
    if(!binding_ || !target_ || !ScopedRenderTarget::nativeCpuOwns(picture)) return false;
    if(world_) throw std::logic_error("nested session world pass");
    const auto& root=target_->pictureView();
    if(picture.rect.x || picture.rect.y || picture.rect.w!=root.rect.w || picture.rect.h!=root.rect.h)
      throw std::logic_error("world pass requires picture root");
    if(percent<=100) return false;
    world_=std::make_unique<NativeCpuTarget::WorldPass>(*target_,percent);
    return true;
  }
  void endWorld() noexcept { world_.reset(); }
  // Only a successfully presented frame may be handed back to legacy code.
  void endFrame(bool presented=false) {
    endWorld();
    if(binding_) completed_=presented;
    binding_.reset();
  }
  // Legacy drawing supersedes any previously completed native picture.
  void invalidateCompleted() noexcept { completed_=false; }
  // Explicit one-time transition, not a per-frame synchronization. Preserve
  // stride padding and never copy a frame into a different picture generation.
  bool restoreLegacy(const SurfaceView& picture) {
    if(ScopedRenderTarget::active())
      throw std::logic_error("cannot restore legacy picture during a render scope");
    if(!completed_ || !target_) return false;
    picture.validate();
    const auto& old=target_->pictureView();
    if(!old.aliases(picture) || old.generation!=picture.generation ||
       picture.rect.x || picture.rect.y || picture.rect.w!=old.rect.w ||
       picture.rect.h!=old.rect.h)
      throw std::logic_error("native transition picture mismatch");
    const auto pixels=target_->captureView(picture);
    auto* dst=picture.cpuWrite();
    for(int y=0;y<picture.rect.h;++y)
      std::memcpy(dst+size_t(y)*picture.storage->stride(),
                  pixels.data()+size_t(y)*picture.rect.w,picture.rect.w);
    completed_=false;
    return true;
  }
  void reset() {
    endFrame();
    target_.reset();
    completed_=false;
  }
};
}
