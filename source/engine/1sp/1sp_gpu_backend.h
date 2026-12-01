#include <sstream>
#pragma once
#include "1sp_render.h"
#include "1sp_gl.h"
#include "1sp_gpu_geometry.h"
#include "1sp_viewport.h"
#include "1sp_visual_phase.h"
#include <string>
#include <cmath>

namespace ff_render {
// Apply projected geometry only to a full native root. Keep the original
// artwork dimensions and all asset/effect fields for the decoder.
inline bool apply_native_sprite_geometry(Command& c,const ff_gpu::RenderViewport& viewport,
                                         const ff_gpu::NativeSpriteGeometry& g)
{
  if((c.op!=Operation::sprite && c.op!=Operation::glyph) || c.coordinates!=Coordinates::parity ||
     (c.op==Operation::sprite && c.mode==4 && !c.nativeShadow) ||
     !c.destination.storage || c.destination.rect.x || c.destination.rect.y ||
     c.destination.rect.w!=viewport.w || c.destination.rect.h!=viewport.h ||
     c.destination.storage->bounds().w!=viewport.w ||
     c.destination.storage->bounds().h!=viewport.h ||
     !std::isfinite(g.w)||!std::isfinite(g.h)||g.w<=0||g.h<=0 ||
     !contains({0,0,viewport.w,viewport.h},{g.clip.x,g.clip.y,g.clip.w,g.clip.h})) return false;
  c.destination.validate();
  c.coordinates=Coordinates::fractional16;
  c.x16=g.x16; c.y16=g.y16; c.nativeW=g.w; c.nativeH=g.h;
  c.clip={g.clip.x,g.clip.y,g.clip.w,g.clip.h};
  return true;
}

// Convert logical rectangle coverage to physical pixel-center coverage.
// Unlike sprites, solid fills have no sampling phase to retain. Keep the
// command in parity coordinates because the resulting rectangle is integral.
inline bool project_native_rectangle(Command& c,const ff_gpu::RenderViewport& viewport,
                                     double left,double top,double right,double bottom)
{
  if((c.op!=Operation::rectangle && c.op!=Operation::effect) ||
     c.coordinates!=Coordinates::parity || !c.destination.storage ||
     c.destination.rect.x || c.destination.rect.y ||
     c.destination.rect.w!=viewport.w || c.destination.rect.h!=viewport.h ||
     c.destination.storage->bounds().w!=viewport.w ||
     c.destination.storage->bounds().h!=viewport.h) return false;
  c.destination.validate();
  ff_gpu::ViewTransform view{};
  ff_gpu::CopyBounds bounds{};
  if(!viewport.transform(0,0,view) ||
     !ff_gpu::drawable_scissor(viewport.w,viewport.h,
       left*view.pixels_per_unit_x,top*view.pixels_per_unit_y,
       right*view.pixels_per_unit_x,bottom*view.pixels_per_unit_y,bounds)) return false;
  c.area={bounds.x,viewport.h-bounds.y-bounds.h,bounds.w,bounds.h};
  c.clip={0,0,viewport.w,viewport.h};
  return true;
}

// The sampled LUT reads one index before writing the destination. Map the
// logical sample point to its containing physical pixel, never a CPU readback.
// Reject samples outside the native root rather than clamping to another color.
inline bool project_native_sampled_effect(Command& c,const ff_gpu::RenderViewport& viewport,
       double left,double top,double right,double bottom,double sample_x,double sample_y)
{
  if(c.op!=Operation::sampledEffect || c.coordinates!=Coordinates::parity ||
     !c.destination.storage || !c.source.aliases(c.destination) ||
     c.source.rect.x || c.source.rect.y ||
     c.source.rect.w!=viewport.w || c.source.rect.h!=viewport.h ||
     c.lut.size()!=256) return false;
  c.source.validate();
  ff_gpu::ViewTransform view{};
  if(!viewport.transform(0,0,view)) return false;
  const double sx=sample_x*view.pixels_per_unit_x,sy=sample_y*view.pixels_per_unit_y;
  if(!std::isfinite(sx)||!std::isfinite(sy)||sx<0||sy<0||
     sx>=viewport.w||sy>=viewport.h) return false;
  // Use the same rectangle projection without mutating the input on failure.
  Command projected(Operation::rectangle,c.destination);
  if(!project_native_rectangle(projected,viewport,left,top,right,bottom)) return false;
  c.area=projected.area; c.clip=projected.clip;
  c.sourceArea={int(std::floor(sx)),int(std::floor(sy)),1,1};
  return true;
}

// Same-root copies in native pixels retain snapshot/row ordering.
// A destination pixel center i+0.5 samples floor(i+0.5+translation).
// For pure translation this is a constant integer source displacement;
// exact half ties select the increasing top-left source coordinate.
inline bool project_native_copy(Command& c,const ff_gpu::RenderViewport& viewport,
       double sx,double sy,double dx,double dy,double w,double h)
{
  if(c.op!=Operation::copy || c.coordinates!=Coordinates::parity ||
     !c.destination.storage || !c.source.aliases(c.destination) ||
     c.source.rect.x || c.source.rect.y ||
     c.source.rect.w!=viewport.w || c.source.rect.h!=viewport.h ||
     c.transparent < -1 || c.transparent > 255 ||
     !std::isfinite(w)||!std::isfinite(h)||w<0||h<0) return false;
  c.source.validate();
  ff_gpu::ViewTransform view{};
  if(!viewport.transform(0,0,view)) return false;
  const double tx=(sx-dx)*view.pixels_per_unit_x;
  const double ty=(sy-dy)*view.pixels_per_unit_y;
  if(!std::isfinite(tx)||!std::isfinite(ty)) return false;
  // floor, not round: match the CPU floor of fractional origins
  const double ix=std::floor(tx),iy=std::floor(ty);
  if(std::abs(ix)>viewport.w||std::abs(iy)>viewport.h) return false;
  Command projected(Operation::rectangle,c.destination);
  if(!project_native_rectangle(projected,viewport,dx,dy,dx+w,dy+h)) return false;
  // Clip destination and source together without changing translation.
  const auto a=projected.area;
  const int64_t l=std::max<int64_t>(a.x,-int64_t(ix));
  const int64_t t=std::max<int64_t>(a.y,-int64_t(iy));
  const int64_t r=std::min<int64_t>(int64_t(a.x)+a.w,int64_t(viewport.w)-int64_t(ix));
  const int64_t b=std::min<int64_t>(int64_t(a.y)+a.h,int64_t(viewport.h)-int64_t(iy));
  if(r<=l||b<=t) {
    c.area={0,0,0,0}; c.sourceArea=c.area;
  } else {
    c.area={int(l),int(t),int(r-l),int(b-t)};
    c.sourceArea={int(l+int64_t(ix)),int(t+int64_t(iy)),int(r-l),int(b-t)};
  }
  c.clip=projected.clip;
  return true;
}

// Translate a canonical legacy-picture command to a separate physical root.
// Source/destination subviews are expressed in root-local legacy pixels.
// The caller owns both roots and must keep the logical root out of CPU paths.
// Unsupported commands fail explicitly; never dispatch to a CPU fallback.
enum class NativeProjectionScope { overlay, world, hud };

inline bool project_native_legacy_command(const Command& logical,
    const SurfaceView& physical,const ff_gpu::RenderViewport& viewport,
    int picture_w,int picture_h,Command& out,
    NativeProjectionScope scope=NativeProjectionScope::overlay,int zoom=100,
    bool expandedWorldRoot=false)
{
  if(picture_w<=0||picture_h<=0||!logical.destination.storage||
     !physical.storage||logical.coordinates!=Coordinates::parity||
     physical.rect.x||physical.rect.y||
     physical.rect.w!=viewport.w||physical.rect.h!=viewport.h||
     logical.destination.aliases(physical)) return false;
  logical.destination.validate(); physical.validate();
  const auto bounds=logical.destination.storage->bounds();
  if(bounds.w!=picture_w||bounds.h!=picture_h) return false;
  const auto d=logical.destination.rect;
  const double ux=viewport.world_w/picture_w,uy=viewport.world_h/picture_h;
  if(!std::isfinite(ux)||!std::isfinite(uy)||ux<=0||uy<=0) return false;
  // The HUD retains stock logical anchors and is projected exactly once
  // into the centered stock rectangle. Overlays ignore world zoom.
  int extent_w=picture_w,extent_h=picture_h;
  // An explicitly expanded world root already includes both zoom margins.
  // Its commands and clips are root-local; applying the centered offset a
  // second time would shrink the scene and lose the newly gathered edges.
  if(expandedWorldRoot && scope!=NativeProjectionScope::world) return false;
  if(expandedWorldRoot || (scope!=NativeProjectionScope::overlay && zoom!=100)) {
    if(viewport.world_w<1||viewport.world_h<1||viewport.world_w>32767||
       viewport.world_h>32767||std::floor(viewport.world_w)!=viewport.world_w||
       std::floor(viewport.world_h)!=viewport.world_h) return false;
    const auto z=zoom_extent(int(viewport.world_w),int(viewport.world_h),zoom);
    if(!z.valid()) return false;
    const int logical_w=expandedWorldRoot?z.width:z.base_w;
    const int logical_h=expandedWorldRoot?z.height:z.base_h;
    if(picture_w%logical_w||picture_h%logical_h) return false;
    if(expandedWorldRoot && picture_w/logical_w!=picture_h/logical_h) return false;
    const int64_t ew=int64_t(z.width)*(picture_w/logical_w);
    const int64_t eh=int64_t(z.height)*(picture_h/logical_h);
    if(ew>32767||eh>32767) return false;
    extent_w=int(ew); extent_h=int(eh);
  }
  const int64_t margin_x=int64_t(extent_w-picture_w)*32768;
  const int64_t margin_y=int64_t(extent_h-picture_h)*32768;
  auto mappedQuad=[&](int64_t x,int64_t y,int64_t w,int64_t h) {
    return project_quad(x+margin_x,y+margin_y,w,h,extent_w,extent_h,
                        viewport.w,viewport.h);
  };
  Command c=logical;
  c.destination=physical;
  if(logical.source.aliases(logical.destination)) c.source=physical;
  const auto a=logical.op==Operation::clear?Rect{0,0,d.w,d.h}:logical.area;
  if(a.w<0||a.h<0) return false;
  if(logical.logicalSpriteOrigin && logical.op!=Operation::sprite) return false;
  if(logical.logicalRectangleOrigin && logical.op!=Operation::rectangle) return false;
  const bool exactOrigin=logical.logicalSpriteOrigin||logical.logicalRectangleOrigin;
  auto physicalQuad=[&](NativeQuad& q) {
    constexpr int64_t limit=int64_t(2147483647)*65536;
    const int64_t ox=int64_t(d.x)*65536,oy=int64_t(d.y)*65536;
    const int64_t x=exactOrigin?logical.logicalX16:int64_t(a.x)*65536;
    const int64_t y=exactOrigin?logical.logicalY16:int64_t(a.y)*65536;
    const int64_t w=int64_t(a.w)*65536,h=int64_t(a.h)*65536;
    if(x < -limit || x>limit || y < -limit || y>limit ||
       w>limit || h>limit || picture_w>32767 || picture_h>32767 ||
       viewport.w<=0 || viewport.h<=0 || viewport.w>32767 || viewport.h>32767)
      return false;
    q=mappedQuad(x+ox,y+oy,w,h);
    return true;
  };
  const auto clip=logical.clip;
  if(!contains({0,0,d.w,d.h},clip)) return false;
  auto pixelRect=[&](const NativeQuad& q) {
    const int l=fixed_pixel_edge(q.x,viewport.w);
    const int t=fixed_pixel_edge(q.y,viewport.h);
    const int r=fixed_pixel_edge(q.x+q.w,viewport.w);
    const int b=fixed_pixel_edge(q.y+q.h,viewport.h);
    return Rect{l,t,r-l,b-t};
  };
  auto physicalClip=[&]() {
    return pixelRect(mappedQuad((int64_t(d.x)+clip.x)*65536,
      (int64_t(d.y)+clip.y)*65536,int64_t(clip.w)*65536,
      int64_t(clip.h)*65536));
  };
  // Validate the common bounded projection once, before projecting any clip.
  NativeQuad quad{};
  if(!physicalQuad(quad)) return false;
  if(logical.op==Operation::rectangle||logical.op==Operation::clear||
     logical.op==Operation::effect) {
    if(!logical.logicalRectangleOrigin && !contains(clip,a)) return false;
    if(c.op==Operation::clear) c.op=Operation::rectangle;
    c.area=pixelRect(quad);
    if(logical.logicalRectangleOrigin) {
      const auto sc=physicalClip();
      const int l=std::max(c.area.x,sc.x),t=std::max(c.area.y,sc.y);
      const int r=std::min(c.area.x+c.area.w,sc.x+sc.w);
      const int b=std::min(c.area.y+c.area.h,sc.y+sc.h);
      c.area={l,t,std::max(0,r-l),std::max(0,b-t)};
      c.logicalRectangleOrigin=false;
      c.logicalX16=c.logicalY16=0;
    }
    c.clip={0,0,viewport.w,viewport.h};
  } else if(logical.op==Operation::sampledEffect||logical.op==Operation::copy) {
    if(!contains(clip,a)) return false;
    logical.source.validate();
    const auto s=logical.source.rect;
    const auto sa=logical.sourceArea;
    if(!contains({0,0,s.w,s.h},sa)) return false;
    if(logical.op==Operation::sampledEffect) {
      if(!logical.source.aliases(logical.destination)||sa.w!=1||sa.h!=1||
         c.lut.size()!=256) return false;
      const auto sx=project_edge((int64_t(s.x)+sa.x)*65536+32768+margin_x,extent_w,viewport.w);
      const auto sy=project_edge((int64_t(s.y)+sa.y)*65536+32768+margin_y,extent_h,viewport.h);
      if(sx<0||sy<0||sx>=int64_t(viewport.w)*65536||sy>=int64_t(viewport.h)*65536)
        return false;
      c.sourceArea={int(sx/65536),int(sy/65536),1,1};
      c.area=pixelRect(quad);
      c.clip={0,0,viewport.w,viewport.h};
    } else {
      if(sa.w!=a.w||sa.h!=a.h) return false;
      if(logical.source.aliases(logical.destination)) {
        if(c.transparent < -1 || c.transparent > 255) return false;
        const int ix=project_translation(s.x+sa.x-d.x-a.x,extent_w,viewport.w);
        const int iy=project_translation(s.y+sa.y-d.y-a.y,extent_h,viewport.h);
        const auto dest=pixelRect(quad);
        const auto pair=clip_copy({dest.x+ix,dest.y+iy,dest.x,dest.y,dest.w,dest.h},
                                   viewport.w,viewport.h);
        c.area={pair.dx,pair.dy,pair.w,pair.h};
        c.sourceArea={pair.sx,pair.sy,pair.w,pair.h};
        c.clip={0,0,viewport.w,viewport.h};
      } else {
        c.x16=quad.x; c.y16=quad.y;
        c.coordinates=Coordinates::fractional16;
        c.nativeW=double(quad.w)/65536.0; c.nativeH=double(quad.h)/65536.0;
        c.clip=physicalClip();
      }
    }
  } else if(logical.op==Operation::sprite||logical.op==Operation::glyph) {
    // Retain artwork scale and decode dimensions; only raster geometry changes.
    // Preserve the 2D translation recorded by the original emitter. Never
    // reconstruct it using division/modulo of a signed linear byte offset.
    if(logical.op==Operation::sprite&&logical.mode==4) {
      if(!logical.logicalShadow||!logical.source.aliases(logical.destination)||
         logical.logicalShadowDx < -int64_t(picture_w) ||
         logical.logicalShadowDx > picture_w ||
         logical.logicalShadowDy < -int64_t(picture_h) ||
         logical.logicalShadowDy > picture_h ||
         logical.shadowOffset!=logical.logicalShadowDy*logical.destination.storage->stride()+
                               logical.logicalShadowDx) return false;
      // Preserve the GPU pixel-center half-tie rule, using exact rational
      // arithmetic rather than a floating point multiply/divide.
      const int ix=project_translation(int(logical.logicalShadowDx),extent_w,viewport.w);
      const int iy=project_translation(int(logical.logicalShadowDy),extent_h,viewport.h);
      if(std::abs(ix)>viewport.w||std::abs(iy)>viewport.h) return false;
      c.nativeShadow=true; c.shadowDx=int(ix); c.shadowDy=int(iy);
      c.shadowOffset=0;
    }
    ff_gpu::NativeSpriteGeometry g{};
    g.x16=quad.x; g.y16=quad.y;
    g.w=double(quad.w)/65536.0; g.h=double(quad.h)/65536.0;
    const auto sc=physicalClip();
    g.clip={sc.x,sc.y,sc.w,sc.h};
    if(!apply_native_sprite_geometry(c,viewport,g)) return false;
    c.logicalSpriteOrigin=false;
    c.logicalX16=c.logicalY16=0;
  } else return false;
  out=std::move(c);
  return true;
}

// Single indexed scene, one owning render thread/context. The caller must end
// the pass before resizing/destroying the GL context or using legacy GL paths.
// A new pass clears the scene; capture is explicit, never per command.
class GpuBackend final : public Backend {
  SurfaceView root_;
  bool active_=false;
  const bool atlas_,batch_;
  struct PendingSprite {
    uint64_t id,revision;
    int sw,sh;
    float x,y,w,h;
    std::vector<uint8_t> definition;
  };
  struct PendingBatch {
    int cx=0,cy=0,cw=0,ch=0;
    std::vector<PendingSprite> sprites;
  } pending_;
  void flushBatch() {
    if(pending_.sprites.empty()) return;
    VdGlAtlasInstance instances[32];
    int count=0;
    for(const auto& c:pending_.sprites)
      instances[count++]={c.id,c.revision,c.definition.data(),c.definition.size(),
                          c.sw,c.sh,c.x,c.y,c.w,c.h};
    const bool ok=vd_gl_scene_atlas_batch(instances,count,
      pending_.cx,pending_.cy,pending_.cw,pending_.ch);
    pending_.sprites.clear();
    if(!ok) fail();
  }
  uint64_t sceneGeneration_=0;
  void validatePass() {
    if(!active_) throw std::logic_error("no GPU pass");
    if(sceneGeneration_!=vd_gl_scene_generation()) {
      active_=false;
      pending_.sprites.clear();
      root_.storage->invalidateGpu();
      throw std::logic_error("GPU scene generation lost");
    }
    root_.validate();
    if(root_.storage->authority()!=Authority::gpu)
      throw std::logic_error("GPU pass lost authority");
  }
  void validateRoot(const SurfaceView& root) {
    if(active_ || vd_gl_scene_active())
      throw std::logic_error("GPU pass already active");
    root.validate();
    if(root.storage->authority()==Authority::gpu)
      throw std::logic_error("GPU root already owned");
    const auto bounds=root.storage->bounds();
    if(root.storage->role()==Role::cpu || root.rect.x || root.rect.y ||
       root.rect.w!=bounds.w || root.rect.h!=bounds.h)
      throw std::logic_error("GPU pass requires non-CPU root");
  }
  // Legacy flags: hires=0x100; horizontal mirror is baked into the
  // definition, while bit 1 reverses row traversal at draw time.
  void sprite(const Command& c) {
    const auto& d=c.destination;
    const auto a=c.area;
    if(c.artworkType!=0x100 || c.mode<0 || c.mode>6 ||
       c.scale<1 || c.rows<1 || a.w<=0 || a.h<=0 ||
       a.w%c.scale || a.h%c.scale || a.h/c.scale!=c.rows ||
       c.phase<0 || c.definitionMirror<0 || c.definitionMirror>1 ||
       (c.mode!=4 && !c.asset) || c.definition.empty() || (c.mirror&~3) ||
       c.lut.size()!=size_t(c.mode==2 || c.mode==3?256:c.mode==5 || c.mode==6?65536:0))
      throw std::logic_error("unsupported GPU sprite");
    if(!contains({0,0,d.rect.w,d.rect.h},c.clip))
      throw std::logic_error("GPU sprite clip outside view");
    const int cx=d.rect.x+c.clip.x,cy=d.rect.y+c.clip.y;
    const bool native=c.coordinates==Coordinates::fractional16;
    if(native && ((c.mode==4 && !c.nativeShadow) || d.rect.x || d.rect.y ||
       d.rect.w!=root_.rect.w || d.rect.h!=root_.rect.h ||
       !std::isfinite(c.nativeW)||!std::isfinite(c.nativeH) ||
       c.nativeW<=0||c.nativeH<=0 ||
       c.nativeW>std::numeric_limits<float>::max() ||
       c.nativeH>std::numeric_limits<float>::max()))
      throw std::logic_error("unsupported native GPU sprite geometry");
    const double x=native?ff_render::snap_floor_physical(c.x16):double(int64_t(d.rect.x)+a.x);
    const double y=native?ff_render::snap_floor_physical(c.y16):double(int64_t(d.rect.y)+a.y);
    const double w=native?c.nativeW:a.w,h=native?c.nativeH:a.h;
    if(!c.clip.w || !c.clip.h || x>=double(cx)+c.clip.w ||
       y>=double(cy)+c.clip.h || x+w<=cx || y+h<=cy) return;
    if(!std::isfinite(float(x+w)) || !std::isfinite(float(y+h)))
      throw std::logic_error("GPU sprite projected bounds overflow");
    const bool flip=(c.mirror&2)!=0;
    if(c.mode==4) {
      if(native) {
        if(!c.source.aliases(root_) || c.source.rect.x || c.source.rect.y ||
           c.source.rect.w!=root_.rect.w || c.source.rect.h!=root_.rect.h ||
           c.shadowOffset!=0 ||
           !vd_gl_scene_native_shcopy(c.definition.data(),c.definition.size(),
             a.w/c.scale,c.rows,x,y,w,h,flip,cx,cy,c.clip.w,c.clip.h,
             c.shadowDx,c.shadowDy))
          throw std::logic_error("unsupported native GPU shadow copy");
        return;
      }
      // The GL span walker uses tightly packed root byte addresses.
      if(!c.source.aliases(root_) || root_.storage->stride()!=root_.rect.w ||
         c.source.rect.x || c.source.rect.y ||
         c.source.rect.w!=root_.rect.w || c.source.rect.h!=root_.rect.h ||
         x<std::numeric_limits<int>::min() || x>std::numeric_limits<int>::max() ||
         y<std::numeric_limits<int>::min() || y>std::numeric_limits<int>::max() ||
         !vd_gl_scene_shcopy_rle(c.definition.data(),c.definition.size(),
           a.w/c.scale,c.rows,int(x),int(y),c.scale,flip,
           cx,cy,c.clip.w,c.clip.h,c.shadowOffset))
        throw std::logic_error("unsupported GPU shadow copy");
      return;
    }
    const auto slot=uint64_t(c.phase)*6+uint64_t(c.definitionMirror);
    if(c.asset>std::numeric_limits<uint64_t>::max()-slot)
      throw std::logic_error("GPU asset ID overflow");
    if(batch_ && c.mode==0) {
      if(!pending_.sprites.empty() &&
         (pending_.cx!=cx||pending_.cy!=cy||pending_.cw!=c.clip.w||
          pending_.ch!=c.clip.h||pending_.sprites.size()==32))
        flushBatch();
      if(pending_.sprites.empty()) {
        pending_.cx=cx; pending_.cy=cy; pending_.cw=c.clip.w; pending_.ch=c.clip.h;
      }
      pending_.sprites.push_back({c.asset+slot,c.revision,a.w/c.scale,c.rows,
        float(x),float(y+(flip?h:0)),float(w),flip?-float(h):float(h),c.definition});
      return;
    }
    if(atlas_) {
      if(!vd_gl_scene_atlas_effect_clipped(c.asset+slot,c.revision,c.definition.data(),
         c.definition.size(),a.w/c.scale,c.rows,float(x),
         float(y+(flip?h:0)),float(w),flip?-float(h):float(h),
         c.mode,c.color,c.lut.empty()?nullptr:c.lut.data(),unsigned(c.lut.size()),
         cx,cy,c.clip.w,c.clip.h))
        throw std::logic_error("GPU atlas sprite draw failed: asset="+std::to_string(c.asset)+
          " phase="+std::to_string(c.phase)+" revision="+std::to_string(c.revision));
      return;
    }
    const auto texture=vd_gl_asset_texture(c.asset+slot,c.revision,c.definition.data(),
                                           c.definition.size(),a.w/c.scale,c.rows);
    if(!texture)
      throw std::logic_error("GPU sprite texture unavailable: asset="+std::to_string(c.asset)+
        " phase="+std::to_string(c.phase)+" revision="+std::to_string(c.revision)+
        " width="+std::to_string(a.w/c.scale)+" rows="+std::to_string(c.rows)+
        " definition bytes="+std::to_string(c.definition.size())+" reason="+vd_gl_asset_error());
    if(!vd_gl_scene_effect_clipped(texture,float(x),
       float(y+(flip?h:0)),float(w),flip?-float(h):float(h),
       c.mode,c.color,c.lut.empty()?nullptr:c.lut.data(),unsigned(c.lut.size()),
       cx,cy,c.clip.w,c.clip.h))
      throw std::logic_error("GPU sprite draw failed");
  }
  void fail() {
    if(active_) end();
    else if(root_.storage) root_.storage->invalidateGpu();
    throw std::logic_error("strict GPU command failed");
  }
public:
  explicit GpuBackend(bool atlas=false,bool batch=false):atlas_(atlas),batch_(batch) {
    if(batch&&!atlas) throw std::logic_error("GPU batching requires atlas");
  }
  GpuBackend(const GpuBackend&)=delete;
  GpuBackend& operator=(const GpuBackend&)=delete;
  ~GpuBackend() override { end(); }
  void begin(SurfaceView root, uint8_t color) {
    validateRoot(root);
    root_=root;
    if(!vd_gl_scene_resize(root.rect.w,root.rect.h) || !vd_gl_scene_begin(color)) fail();
    sceneGeneration_=vd_gl_scene_generation();
    active_=true;
    root_.storage->gpuWritten();
  }
  // Explicit transition from authoritative CPU bytes; one upload per pass.
  // GPU-only data cannot be used as a CPU seed, even after context loss.
  void beginSeeded(SurfaceView root) {
    validateRoot(root);
    if(root.storage->role()!=Role::synchronized)
      throw std::logic_error("seed requires synchronized root");
    const auto* src=root.cpuRead();
    std::vector<uint8_t> packed(size_t(root.rect.w)*root.rect.h);
    for(int y=0;y<root.rect.h;++y)
      std::memcpy(packed.data()+size_t(y)*root.rect.w,
                  src+size_t(y)*root.storage->stride(),root.rect.w);
    root_=root;
    if(!vd_gl_scene_resize(root.rect.w,root.rect.h) ||
       !vd_gl_scene_seed(packed.data(),root.rect.w,root.rect.h) ||
       !vd_gl_scene_begin_seeded()) fail();
    sceneGeneration_=vd_gl_scene_generation();
    active_=true;
    root_.storage->gpuWritten();
  }
  void end() {
    pending_.sprites.clear(); // retiring/failed pass has no observable output
    if(!active_) return;
    if(sceneGeneration_==vd_gl_scene_generation()) vd_gl_scene_end();
    active_=false;
    root_.storage->invalidateGpu();
  }
  // Explicit CPU handoff; no per-command transfers. The pass is closed
  // before CPU bytes become authoritative again.
  void endReadback() {
    validatePass();
    if(root_.storage->role()!=Role::synchronized)
      throw std::logic_error("readback requires synchronized root");
    auto bytes=capture();
    root_.storage->readbackPacked(bytes);
    vd_gl_scene_end();
    active_=false;
    // No GPU lease survives the handoff. Keep CPU bytes and existing CPU
    // views valid; the scene may be reused by a different backend.
    root_.storage->cpuWrite();
  }
  // Capture while the pass owns the scene; the returned bytes are tightly
  // packed and independent of the surface stride.
  std::vector<uint8_t> capture() {
    validatePass();
    flushBatch();
    std::vector<uint8_t> bytes(size_t(root_.rect.w)*root_.rect.h);
    if(!vd_gl_scene_read_indices(bytes.data(),bytes.size())) fail();
    return bytes;
  }
  void presentView(const SurfaceView& view,const unsigned* palette,
                   int out_w,int out_h,Rect dst) override {
    validatePass();
    view.validate();
    if(!view.aliases(root_) || view.rect.x || view.rect.y ||
       view.rect.w!=root_.rect.w || view.rect.h!=root_.rect.h || !palette)
      throw std::logic_error("presentation requires full GPU root");
    if(out_w<=0 || out_h<=0 || dst.w<=0 || dst.h<=0) return;
    // Temporarily detach the indexed target for palette resolution.
    // Resume the same scene without clearing, seeding or readback.
    flushBatch();
    vd_gl_scene_end();
    active_=false;
    vd_gl_palette(palette);
    if(!vd_gl_scene_present(out_w,out_h,dst.x,dst.y,dst.w,dst.h) ||
       !vd_gl_scene_begin_seeded()) fail();
    active_=true;
  }
  std::vector<uint8_t> captureView(const SurfaceView& view) override {
    validatePass();
    view.validate();
    if(!view.aliases(root_)) throw std::logic_error("capture outside GPU root");
    const auto full=capture();
    std::vector<uint8_t> out(size_t(view.rect.w)*view.rect.h);
    for(int y=0;y<view.rect.h;++y)
      std::memcpy(out.data()+size_t(y)*view.rect.w,
                  full.data()+size_t(view.rect.y+y)*root_.rect.w+view.rect.x,view.rect.w);
    return out;
  }
  // One scene copy and one draw: out = table[set][previous]. pixels are RG8
  // (set, coverage) top-down at physical root size; table is 256x256 bytes.
  void nightSets(const std::vector<uint8_t>& pixels,int w,int h,const uint8_t* table) {
    validatePass();
    if(w!=root_.rect.w||h!=root_.rect.h||pixels.size()!=size_t(w)*h*2)
      throw std::logic_error("invalid GPU night set map");
    flushBatch();
    const unsigned texture=vd_gl_sprite_create(w,h,pixels.data());
    if(!texture) throw std::logic_error("GPU night set upload failed");
    const int ok=vd_gl_scene_effect(texture,0,0,float(w),float(h),5,0,table,65536);
    vd_gl_sprite_free(texture);
    if(!ok) throw std::logic_error("GPU night set draw failed");
  }
  void execute(const Command& c) override {
    validatePass();
    try {
      c.destination.validate(); c.source.validate();
      const auto& d=c.destination;
      if(!d.aliases(root_) || (c.coordinates!=Coordinates::parity &&
         (c.coordinates!=Coordinates::fractional16 ||
          (c.op!=Operation::sprite && c.op!=Operation::glyph && c.op!=Operation::copy))))
        throw std::logic_error("unsupported GPU destination or coordinates");
      if(c.op!=Operation::sprite||c.mode!=0) flushBatch();
      if(c.op==Operation::sprite) { sprite(c); return; }
      if(c.op==Operation::glyph) {
        const auto a=c.area;
        const bool native=c.coordinates==Coordinates::fractional16;
        if(c.scale<1 || a.w<=0 || a.h<=0 || a.w%c.scale || a.h%c.scale ||
           (c.mirror&~2) ||
           (!native && (!contains({0,0,d.rect.w,d.rect.h},a) || !contains(c.clip,a))) ||
           (native && (d.rect.x || d.rect.y || d.rect.w!=root_.rect.w ||
             d.rect.h!=root_.rect.h || !contains({0,0,d.rect.w,d.rect.h},c.clip) ||
             !std::isfinite(c.nativeW)||!std::isfinite(c.nativeH) ||
             c.nativeW<=0||c.nativeH<=0 ||
             c.nativeW>std::numeric_limits<float>::max() ||
             c.nativeH>std::numeric_limits<float>::max())) ||
           c.coverage.size()!=size_t(a.w/c.scale)*(a.h/c.scale) ||
           c.coverage.size()>std::numeric_limits<size_t>::max()/2)
          throw std::logic_error("invalid GPU glyph");
        const double x=native?ff_render::snap_floor_physical(c.x16):double(d.rect.x)+a.x;
        const double y=native?ff_render::snap_floor_physical(c.y16):double(d.rect.y)+a.y;
        const double w=native?c.nativeW:a.w,h=native?c.nativeH:a.h;
        if(native && (!c.clip.w||!c.clip.h||x>=double(c.clip.x)+c.clip.w||
          y>=double(c.clip.y)+c.clip.h||x+w<=c.clip.x||y+h<=c.clip.y)) return;
        if(!std::isfinite(float(x+w))||!std::isfinite(float(y+h)))
          throw std::logic_error("GPU glyph projected bounds overflow");
        std::vector<uint8_t> pixels(c.coverage.size()*2);
        for(size_t i=0;i<c.coverage.size();++i)
          pixels[2*i+1]=c.coverage[i]?1:0;
        const bool cached=a.w/c.scale<=8 && a.h/c.scale<=8;
        const auto texture=cached
          ?vd_gl_scene_cached_glyph(a.w/c.scale,a.h/c.scale,pixels.data(),pixels.size())
          :vd_gl_sprite_create(a.w/c.scale,a.h/c.scale,pixels.data());
        if(!texture) throw std::logic_error("GPU glyph upload failed");
        const bool flip=(c.mirror&2)!=0;
        const int ok=native
          ?vd_gl_scene_effect_clipped(texture,float(x),float(y+(flip?h:0)),
                 float(w),flip?-float(h):float(h),1,c.color,nullptr,0,
                 c.clip.x,c.clip.y,c.clip.w,c.clip.h)
          :vd_gl_scene_effect(texture,float(x),float(y+(flip?h:0)),
                 float(w),flip?-float(h):float(h),1,c.color,nullptr,0);
        if(!cached) vd_gl_sprite_free(texture);
        if(!ok) throw std::logic_error("GPU glyph draw failed");
        return;
      }
      if(c.op==Operation::copy && c.coordinates==Coordinates::fractional16) {
        const auto b=c.sourceArea;
        if(c.source.aliases(root_)||!contains({0,0,c.source.rect.w,c.source.rect.h},b)||
           !contains({0,0,d.rect.w,d.rect.h},c.clip)||d.rect.x||d.rect.y||
           d.rect.w!=root_.rect.w||d.rect.h!=root_.rect.h||
           c.transparent < -1||c.transparent>255||
           !std::isfinite(c.nativeW)||!std::isfinite(c.nativeH)||
           c.nativeW<0||c.nativeH<0||
           c.nativeW>std::numeric_limits<float>::max()||
           c.nativeH>std::numeric_limits<float>::max())
          throw std::logic_error("invalid native external copy");
        if(!b.w||!b.h||!c.clip.w||!c.clip.h||!c.nativeW||!c.nativeH) return;
        if(size_t(b.w)>std::numeric_limits<size_t>::max()/2/size_t(b.h))
          throw std::logic_error("native copy allocation overflow");
        const auto* bytes=c.source.cpuRead();
        const auto stride=c.source.storage->stride();
        std::vector<uint8_t> pixels(size_t(b.w)*b.h*2);
        for(int y=0;y<b.h;++y) for(int x=0;x<b.w;++x) {
          const auto i=2*(size_t(y)*b.w+x);
          pixels[i]=bytes[size_t(b.y+y)*stride+b.x+x]; pixels[i+1]=1;
        }
        const bool cached=c.cacheCopySource&&pixels.size()<=8u*1024u*1024u;
        const unsigned texture=cached
          ?vd_gl_scene_cached_copy_source(b.w,b.h,pixels.data(),pixels.size())
          :vd_gl_sprite_create(b.w,b.h,pixels.data());
        if(!texture) throw std::logic_error("native external copy upload failed");
        const int ok=vd_gl_scene_copy_scaled(texture,float(ff_render::snap_floor_physical(c.x16)),
          float(ff_render::snap_floor_physical(c.y16)),float(c.nativeW),float(c.nativeH),
          c.clip.x,c.clip.y,c.clip.w,c.clip.h,c.transparent);
        if(!cached) vd_gl_sprite_free(texture);
        if(!ok) throw std::logic_error("native external copy draw failed");
        return;
      }
      const Rect a=c.op==Operation::clear?Rect{0,0,d.rect.w,d.rect.h}:c.area;
      if(!contains({0,0,d.rect.w,d.rect.h},a) || !contains(c.clip,a))
        throw std::logic_error("unresolved GPU command");
      if(c.op!=Operation::clear && c.op!=Operation::rectangle &&
         c.op!=Operation::effect && c.op!=Operation::sampledEffect && c.op!=Operation::copy)
        throw std::logic_error("GPU operation not migrated");
      if(!a.w || !a.h) return;
      const int x=d.rect.x+a.x,y=d.rect.y+a.y;
      int ok=0;
      if(c.op==Operation::clear || c.op==Operation::rectangle) {
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,c.color,nullptr);
      } else if(c.op==Operation::sampledEffect) {
        const auto& s=c.source;
        const auto b=c.sourceArea;
        if(c.lut.size()!=256 || !s.aliases(root_) || b.w!=1 || b.h!=1 ||
           !contains({0,0,s.rect.w,s.rect.h},b))
          throw std::logic_error("invalid GPU sampled LUT command");
        ok=vd_gl_scene_sampled_effect(x,y,a.w,a.h,s.rect.x+b.x,s.rect.y+b.y,c.lut.data());
      } else if(c.op==Operation::effect) {
        if(c.lut.size()!=256) throw std::logic_error("GPU rectangle LUT size");
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,0,c.lut.data());
      } else {
        const auto& s=c.source;
        const auto b=c.sourceArea;
        if(b.w!=a.w || b.h!=a.h ||
           !contains({0,0,s.rect.w,s.rect.h},b) ||
           c.transparent < -1 || c.transparent > 255)
          throw std::logic_error("unsupported GPU copy source");
        const int sx=s.rect.x+b.x,sy=s.rect.y+b.y;
        if(s.aliases(root_)) {
          // A keyed legacy copy with no excluded index still walks pixels,
          // whereas the GL unkeyed path uses row memmove. Reject the unusual
          // combination rather than silently changing overlapping semantics.
          if(c.copyOrder==CopyOrder::legacyRows && c.keyedCopy && c.transparent<0)
            throw std::logic_error("GPU keyed copy requires an index");
          ok=c.copyOrder==CopyOrder::snapshot
            ?vd_gl_scene_copy_snapshot(sx,sy,x,y,a.w,a.h,c.transparent)
            :vd_gl_scene_copy(sx,sy,x,y,a.w,a.h,c.transparent);
        } else {
          // Independent CPU-authoritative temporary source. Upload only the
          // requested region, not its root or the destination scene.
          const auto* bytes=s.cpuRead();
          const auto stride=s.storage->stride();
          if(size_t(a.w)>std::numeric_limits<size_t>::max()/2/size_t(a.h))
            throw std::logic_error("GPU copy allocation overflow");
          std::vector<uint8_t> pixels(size_t(a.w)*a.h*2);
          for(int row=0;row<a.h;++row) for(int col=0;col<a.w;++col) {
            auto i=2*(size_t(row)*a.w+col);
            pixels[i]=bytes[size_t(b.y+row)*stride+b.x+col];
            pixels[i+1]=1;
          }
          const bool cached=c.cacheCopySource && pixels.size()<=8u*1024u*1024u;
          unsigned texture=cached
            ?vd_gl_scene_cached_copy_source(a.w,a.h,pixels.data(),pixels.size())
            :vd_gl_sprite_create(a.w,a.h,pixels.data());
          if(!texture) throw std::logic_error("GPU copy source upload failed");
          ok=vd_gl_scene_copy_texture(texture,a.w,a.h,0,0,x,y,a.w,a.h,c.transparent);
          if(!cached) vd_gl_sprite_free(texture);
        }
      }
      if(!ok) throw std::logic_error("GL operation failed");
    } catch(...) {
      end();
      throw;
    }
  }
};
// Strict scoped adapter: the logical root has no CPU pixels. Capture is
// explicitly physical; only a full logical root can be captured/presented.
class NativeCommandBackend final : public Backend {
  SurfaceView logical_,physical_;
  GpuBackend& gpu_;
  ff_gpu::RenderViewport viewport_;
  NativeProjectionScope scope_=NativeProjectionScope::overlay;
  int zoom_=100;
  bool expanded_=false;
  void validate(const SurfaceView& view) const {
    logical_.validate(); physical_.validate(); view.validate();
    if(!view.aliases(logical_)||logical_.storage->authority()!=Authority::gpu||
       physical_.storage->authority()!=Authority::gpu)
      throw std::logic_error("native root ownership lost");
  }
public:
  NativeCommandBackend(SurfaceView logical,SurfaceView physical,GpuBackend& gpu,
                       ff_gpu::RenderViewport viewport)
      :logical_(std::move(logical)),physical_(std::move(physical)),gpu_(gpu),viewport_(viewport) {
    validate(logical_);
    if(logical_.aliases(physical_)||logical_.rect.x||logical_.rect.y||
       logical_.rect.w!=logical_.storage->bounds().w||
       logical_.rect.h!=logical_.storage->bounds().h||
       physical_.rect.x||physical_.rect.y||physical_.rect.w!=viewport_.w||
       physical_.rect.h!=viewport_.h||
       physical_.rect.w!=physical_.storage->bounds().w||
       physical_.rect.h!=physical_.storage->bounds().h)
      throw std::logic_error("invalid native roots");
  }
  // Explicit, exception-safe scope for future mission drawing callsites.
  // Default remains stock; no runtime zoom configuration is wired here.
  class ProjectionScope {
    NativeCommandBackend& backend_;
    NativeProjectionScope saved_;
    int saved_zoom_;
  public:
    ProjectionScope(NativeCommandBackend& backend,NativeProjectionScope scope,int zoom)
      :backend_(backend),saved_(backend.scope_),saved_zoom_(backend.zoom_) {
      if(backend_.expanded_) throw std::logic_error("nested projection inside expanded world");
      backend_.scope_=scope;
      backend_.zoom_=std::max(100,std::min(150,zoom));
    }
    ~ProjectionScope() { backend_.scope_=saved_; backend_.zoom_=saved_zoom_; }
    ProjectionScope(const ProjectionScope&)=delete;
    ProjectionScope& operator=(const ProjectionScope&)=delete;
  };
  // The expanded token is bound only for world drawing. Stock HUD/overlay
  // commands resume after destruction, including exception unwinding.
  class ExpandedWorldScope {
    NativeCommandBackend& backend_;
    SurfaceView saved_;
    NativeProjectionScope saved_scope_;
    int saved_zoom_;
    ScopedRenderTarget::NativeRootScope binding_;
    static SurfaceView checked(NativeCommandBackend& b,SurfaceView next,int zoom) {
      if(b.expanded_) throw std::logic_error("nested expanded world");
      b.validate(b.logical_);
      next.validate();
      const auto w=b.viewport_.world_w,h=b.viewport_.world_h;
      if(!std::isfinite(w)||!std::isfinite(h)||w<1||h<1||w>32767||h>32767||
         std::floor(w)!=w||std::floor(h)!=h)
        throw std::logic_error("invalid stock world extent");
      const auto z=zoom_extent(int(w),int(h),zoom);
      const auto picture=zoom_picture(z,b.logical_.rect.w,b.logical_.rect.h);
      if(!picture.valid()||next.rect.w!=picture.width||next.rect.h!=picture.height)
        throw std::logic_error("invalid expanded world dimensions");
      return next;
    }
  public:
    ExpandedWorldScope(NativeCommandBackend& b,SurfaceView next,int zoom)
      :backend_(b),saved_(b.logical_),saved_scope_(b.scope_),saved_zoom_(b.zoom_),
       binding_(b,b.logical_,checked(b,next,zoom)) {
      backend_.logical_=std::move(next);
      backend_.scope_=NativeProjectionScope::world;
      backend_.zoom_=std::max(100,std::min(150,zoom));
      backend_.expanded_=true;
    }
    ~ExpandedWorldScope() {
      backend_.logical_=std::move(saved_);
      backend_.scope_=saved_scope_;
      backend_.zoom_=saved_zoom_;
      backend_.expanded_=false;
    }
    ExpandedWorldScope(const ExpandedWorldScope&)=delete;
    ExpandedWorldScope& operator=(const ExpandedWorldScope&)=delete;
  };
  void execute(const Command& c) override {
    validate(c.destination);
    Command projected(Operation::rectangle,physical_);
    auto describe=[&](const char* reason) {
      std::ostringstream msg;
      auto rect=[&](const char* name,const Rect& a) {
        msg<<" "<<name<<"=["<<a.x<<","<<a.y<<","<<a.w<<","<<a.h<<"]";
      };
      msg<<"native command: "<<reason<<" op="<<int(c.op)
         <<" mode="<<c.mode<<" scale="<<c.scale<<" rows="<<c.rows
         <<" artwork="<<c.artworkType<<" phase="<<c.phase
         <<" asset="<<c.asset<<" mirror="<<c.mirror
         <<" coordinates="<<int(c.coordinates)
         <<" exact="<<c.logicalSpriteOrigin
         <<" origin16="<<c.logicalX16<<","<<c.logicalY16
         <<" shadow="<<c.logicalShadow
         <<" shadowDelta="<<c.logicalShadowDx<<","<<c.logicalShadowDy
         <<" shadowOffset="<<c.shadowOffset
         <<" aliases="<<c.source.aliases(c.destination)
         <<" transparent="<<c.transparent
         <<" definitionBytes="<<c.definition.size()<<" lutBytes="<<c.lut.size();
      rect("destination",c.destination.rect); rect("source",c.source.rect);
      rect("area",c.area); rect("sourceArea",c.sourceArea); rect("clip",c.clip);
      rect("logicalRoot",logical_.rect); rect("physicalRoot",physical_.rect);
      return msg.str();
    };
    if(!project_native_legacy_command(c,physical_,viewport_,logical_.rect.w,
                                     logical_.rect.h,projected,scope_,zoom_,expanded_))
      throw std::logic_error(describe("projection rejected"));
    try {
      gpu_.execute(projected);
    } catch(const std::logic_error& e) {
      throw std::logic_error(describe(e.what()));
    }
  }
  bool nightSetsAvailable(const SurfaceView& view) const override {
    return expanded_ && scope_==NativeProjectionScope::world && view.aliases(logical_);
  }
  // Same pixel-center reflection contract as NativeCpuTarget::reflectedNightMask.
  void reflectedNightSets(const SurfaceView& view,const uint8_t* sets,int w,int h,int unit,
                          const uint8_t* table) override {
    validate(view);
    if(!nightSetsAvailable(view)||!sets||!table||unit<=0||w/unit<5||h/unit<5||w%unit||h%unit||
       w>logical_.rect.w||h>logical_.rect.h)
      throw std::logic_error("invalid reflected night sets");
    const int ow=physical_.rect.w,oh=physical_.rect.h;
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
    std::vector<int> xs(ow),ys(oh);
    for(int x=0;x<ow;++x) xs[x]=map(x,ow,logical_.rect.w,w,unit);
    for(int y=0;y<oh;++y) ys[y]=map(y,oh,logical_.rect.h,h,unit);
    std::vector<uint8_t> pixels(size_t(ow)*oh*2,0);
    for(int y=0;y<oh;++y) {
      const uint8_t* row=sets+size_t(ys[y])*w;
      uint8_t* out=pixels.data()+size_t(y)*ow*2;
      for(int x=0;x<ow;++x) {
        const uint8_t s=row[xs[x]];
        if(s) { out[2*x]=s; out[2*x+1]=1; }
      }
    }
    gpu_.nightSets(pixels,ow,oh,table);
  }
  void presentView(const SurfaceView& view,const unsigned* palette,int w,int h,Rect dst) override {
    validate(view);
    if(expanded_) throw std::logic_error("cannot present expanded world scope");
    if(view.rect.x||view.rect.y||view.rect.w!=logical_.rect.w||
       view.rect.h!=logical_.rect.h||dst.w!=physical_.rect.w||dst.h!=physical_.rect.h)
      throw std::logic_error("native presentation requires full root without scaling");
    gpu_.presentView(physical_,palette,w,h,dst);
  }
  std::vector<uint8_t> captureView(const SurfaceView& view) override {
    validate(view);
    if(expanded_) throw std::logic_error("cannot capture expanded world scope");
    if(view.rect.x||view.rect.y||view.rect.w!=logical_.rect.w||view.rect.h!=logical_.rect.h)
      throw std::logic_error("native capture requires full root");
    return gpu_.captureView(physical_);
  }
};
} // namespace ff_render
