#include <sstream>
#pragma once
#include "1sp_render.h"
#include "1sp_gl.h"
#include "1sp_gpu_geometry.h"
#include "1sp_viewport.h"
#include "1sp_exact_math.h"
#include <string>
#include <cmath>

namespace ff_render {
// Apply projected geometry only to a full scene root. Keep the original
// artwork dimensions and all asset/effect fields for the decoder.
inline bool apply_scene_sprite_geometry(Command& c,const ff_gpu::RenderViewport& viewport,
                                         const ff_gpu::SceneSpriteGeometry& g)
{
  if((c.op!=Operation::sprite && c.op!=Operation::glyph) || c.coordinates!=Coordinates::legacy ||
     (c.op==Operation::sprite && c.mode==4 && !c.shadowDrawable) ||
     !c.destination.storage || c.destination.rect.x || c.destination.rect.y ||
     c.destination.rect.w!=viewport.w || c.destination.rect.h!=viewport.h ||
     c.destination.storage->bounds().w!=viewport.w ||
     c.destination.storage->bounds().h!=viewport.h ||
     !std::isfinite(g.w)||!std::isfinite(g.h)||g.w<=0||g.h<=0 ||
     !contains({0,0,viewport.w,viewport.h},{g.clip.x,g.clip.y,g.clip.w,g.clip.h})) return false;
  c.destination.validate();
  c.coordinates=Coordinates::exact16;
  c.x16=g.x16; c.y16=g.y16; c.drawW=g.w; c.drawH=g.h;
  c.clip={g.clip.x,g.clip.y,g.clip.w,g.clip.h};
  return true;
}

// Convert logical rectangle coverage to drawable pixel-center coverage.
// Unlike sprites, solid fills have no sampling phase to retain. Keep the
// command in parity coordinates because the resulting rectangle is integral.
inline bool project_rectangle(Command& c,const ff_gpu::RenderViewport& viewport,
                                     double left,double top,double right,double bottom)
{
  if((c.op!=Operation::rectangle && c.op!=Operation::effect) ||
     c.coordinates!=Coordinates::legacy || !c.destination.storage ||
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
// logical sample point to its containing drawable pixel, never a CPU readback.
// Reject samples outside the scene root rather than clamping to another color.
inline bool project_sampled_effect(Command& c,const ff_gpu::RenderViewport& viewport,
       double left,double top,double right,double bottom,double sample_x,double sample_y)
{
  if(c.op!=Operation::sampledEffect || c.coordinates!=Coordinates::legacy ||
     !c.destination.storage || !c.source.aliases(c.destination) ||
     c.source.rect.x || c.source.rect.y ||
     c.source.rect.w!=viewport.w || c.source.rect.h!=viewport.h ||
     (c.lutSize()!=256 && !c.hasRgbEffect())) return false;
  c.source.validate();
  ff_gpu::ViewTransform view{};
  if(!viewport.transform(0,0,view)) return false;
  const double sx=sample_x*view.pixels_per_unit_x,sy=sample_y*view.pixels_per_unit_y;
  if(!std::isfinite(sx)||!std::isfinite(sy)||sx<0||sy<0||
     sx>=viewport.w||sy>=viewport.h) return false;
  // Use the same rectangle projection without mutating the input on failure.
  Command projected(Operation::rectangle,c.destination);
  if(!project_rectangle(projected,viewport,left,top,right,bottom)) return false;
  c.area=projected.area; c.clip=projected.clip;
  c.sourceArea={int(std::floor(sx)),int(std::floor(sy)),1,1};
  return true;
}

// Same-root copies in scene pixels retain snapshot/row ordering.
// A destination pixel center i+0.5 samples floor(i+0.5+translation).
// For pure translation this is a constant integer source displacement;
// exact half ties select the increasing top-left source coordinate.
inline bool project_copy(Command& c,const ff_gpu::RenderViewport& viewport,
       double sx,double sy,double dx,double dy,double w,double h)
{
  if(c.op!=Operation::copy || c.coordinates!=Coordinates::legacy ||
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
  // Same rule R as sprites (pixel centre): round to the nearest drawable pixel.
  const double ix=std::floor(tx+0.5),iy=std::floor(ty+0.5);
  if(std::abs(ix)>viewport.w||std::abs(iy)>viewport.h) return false;
  Command projected(Operation::rectangle,c.destination);
  if(!project_rectangle(projected,viewport,dx,dy,dx+w,dy+h)) return false;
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

// Translate a canonical legacy-picture command to a separate drawable root.
// Source/destination subviews are expressed in root-local legacy pixels.
// The caller owns both roots and must keep the logical root out of CPU paths.
// Unsupported commands fail explicitly; never dispatch to a CPU fallback.
inline bool project_legacy_command(const Command& logical,
    const SurfaceView& drawable,const ff_gpu::RenderViewport& viewport,
    int picture_w,int picture_h,Command& out)
{
  if(picture_w<=0||picture_h<=0||!logical.destination.storage||
     !drawable.storage||logical.coordinates!=Coordinates::legacy||
     drawable.rect.x||drawable.rect.y||
     drawable.rect.w!=viewport.w||drawable.rect.h!=viewport.h||
     logical.destination.aliases(drawable)) return false;
  logical.destination.validate(); drawable.validate();
  const auto bounds=logical.destination.storage->bounds();
  if(bounds.w!=picture_w||bounds.h!=picture_h) return false;
  const auto d=logical.destination.rect;
  const double ux=viewport.world_w/picture_w,uy=viewport.world_h/picture_h;
  if(!std::isfinite(ux)||!std::isfinite(uy)||ux<=0||uy<=0) return false;
  auto mappedQuad=[&](int64_t x,int64_t y,int64_t w,int64_t h) {
    return project_quad(x,y,w,h,picture_w,picture_h,
                        viewport.w,viewport.h);
  };
  Command c=logical;
  c.destination=drawable;
  if(logical.source.aliases(logical.destination)) c.source=drawable;
  const auto a=logical.op==Operation::clear?Rect{0,0,d.w,d.h}:logical.area;
  if(a.w<0||a.h<0) return false;
  if(logical.exactOrigin && logical.op!=Operation::sprite &&
     logical.op!=Operation::rectangle && logical.op!=Operation::sampledEffect) return false;
  const bool exactOrigin=logical.exactOrigin;
  auto drawableQuad=[&](SceneQuad& q) {
    constexpr int64_t limit=int64_t(2147483647)*65536;
    const int64_t ox=int64_t(d.x)*65536,oy=int64_t(d.y)*65536;
    const int64_t x=exactOrigin?logical.exactX16:int64_t(a.x)*65536;
    const int64_t y=exactOrigin?logical.exactY16:int64_t(a.y)*65536;
    const int64_t w=int64_t(a.w)*65536,h=int64_t(a.h)*65536;
    if(x < -limit || x>limit || y < -limit || y>limit ||
       w>limit || h>limit || picture_w>32767 || picture_h>32767 ||
       viewport.w<=0 || viewport.h<=0 || viewport.w>32767 || viewport.h>32767)
      return false;
    q=mappedQuad(x+ox,y+oy,w,h);
    if(logical.groundLock) {
      const auto px=[&](int64_t e){return mappedQuad(e,0,0,0).x;};
      const auto py=[&](int64_t e){return mappedQuad(0,e,0,0).y;};
      const bool halfArt=logical.op==Operation::sprite && logical.scale>0 &&
        int64_t(viewport.w)*2*logical.scale==picture_w &&
        int64_t(viewport.h)*2*logical.scale==picture_h;
      if(halfArt) {
        q.x=snap_cropped_origin(px,x+ox,logical.groundLock->first,int64_t(logical.spriteCropX)*65536);
        q.y=snap_cropped_origin(py,y+oy,logical.groundLock->second,int64_t(logical.spriteCropY)*65536);
      } else {
        q.x+=snap_correction(px,x+ox,logical.groundLock->first);
        q.y+=snap_correction(py,y+oy,logical.groundLock->second);
      }
    }
    return true;
  };
  const auto clip=logical.clip;
  if(!contains({0,0,d.w,d.h},clip)) return false;
  auto pixelRect=[&](const SceneQuad& q) {
    const int l=fixed_pixel_edge(q.x,viewport.w);
    const int t=fixed_pixel_edge(q.y,viewport.h);
    const int r=fixed_pixel_edge(q.x+q.w,viewport.w);
    const int b=fixed_pixel_edge(q.y+q.h,viewport.h);
    return Rect{l,t,r-l,b-t};
  };
  auto drawableClip=[&]() {
    return pixelRect(mappedQuad((int64_t(d.x)+clip.x)*65536,
      (int64_t(d.y)+clip.y)*65536,int64_t(clip.w)*65536,
      int64_t(clip.h)*65536));
  };
  // Validate the common bounded projection once, before projecting any clip.
  SceneQuad quad{};
  if(!drawableQuad(quad)) return false;
  if(logical.op==Operation::rectangle||logical.op==Operation::clear||
     logical.op==Operation::effect) {
    if(!logical.exactOrigin && !contains(clip,a)) return false;
    if(c.op==Operation::clear) c.op=Operation::rectangle;
    c.area=pixelRect(quad);
    if(logical.exactOrigin) {
      const auto sc=drawableClip();
      const int l=std::max(c.area.x,sc.x),t=std::max(c.area.y,sc.y);
      const int r=std::min(c.area.x+c.area.w,sc.x+sc.w);
      const int b=std::min(c.area.y+c.area.h,sc.y+sc.h);
      c.area={l,t,std::max(0,r-l),std::max(0,b-t)};
      c.exactOrigin=false;
      c.exactX16=c.exactY16=0;
    }
    c.clip={0,0,viewport.w,viewport.h};
  } else if(logical.op==Operation::sampledEffect||logical.op==Operation::copy) {
    if(!logical.exactOrigin && !contains(clip,a)) return false;
    logical.source.validate();
    const auto s=logical.source.rect;
    const auto sa=logical.sourceArea;
    if(!logical.exactOrigin && !contains({0,0,s.w,s.h},sa)) return false;
    if(logical.op==Operation::sampledEffect) {
      if(!logical.source.aliases(logical.destination)||sa.w!=1||sa.h!=1||
         (c.lutSize()!=256 && !c.hasRgbEffect())) return false;
      c.area=pixelRect(quad);
      if(logical.exactOrigin) {
        const auto sc=drawableClip();
        const int l=std::max(c.area.x,sc.x),t=std::max(c.area.y,sc.y);
        const int r=std::min(c.area.x+c.area.w,sc.x+sc.w);
        const int b=std::min(c.area.y+c.area.h,sc.y+sc.h);
        c.area={l,t,std::max(0,r-l),std::max(0,b-t)};
        // Preserve the original source pixel center relative to the shifted
        // dot, including its ground-lock correction. Clamp at visible edges.
        const auto sx=quad.x+project_edge((int64_t(sa.x)-a.x)*65536+32768,picture_w,viewport.w);
        const auto sy=quad.y+project_edge((int64_t(sa.y)-a.y)*65536+32768,picture_h,viewport.h);
        c.sourceArea={std::clamp(int(sx/65536),0,viewport.w-1),
          std::clamp(int(sy/65536),0,viewport.h-1),1,1};
        c.exactOrigin=false; c.exactX16=c.exactY16=0;
      } else {
        const auto sx=project_edge((int64_t(s.x)+sa.x)*65536+32768,picture_w,viewport.w);
        const auto sy=project_edge((int64_t(s.y)+sa.y)*65536+32768,picture_h,viewport.h);
        if(sx<0||sy<0||sx>=int64_t(viewport.w)*65536||sy>=int64_t(viewport.h)*65536)
          return false;
        c.sourceArea={int(sx/65536),int(sy/65536),1,1};
      }
      c.clip={0,0,viewport.w,viewport.h};
    } else {
      if(sa.w!=a.w||sa.h!=a.h) return false;
      if(logical.source.aliases(logical.destination)) {
        if(c.transparent < -1 || c.transparent > 255) return false;
        const int ix=project_translation(s.x+sa.x-d.x-a.x,picture_w,viewport.w);
        const int iy=project_translation(s.y+sa.y-d.y-a.y,picture_h,viewport.h);
        const auto dest=pixelRect(quad);
        const auto pair=clip_copy({dest.x+ix,dest.y+iy,dest.x,dest.y,dest.w,dest.h},
                                   viewport.w,viewport.h);
        c.area={pair.dx,pair.dy,pair.w,pair.h};
        c.sourceArea={pair.sx,pair.sy,pair.w,pair.h};
        c.clip={0,0,viewport.w,viewport.h};
      } else {
        c.x16=quad.x; c.y16=quad.y;
        c.coordinates=Coordinates::exact16;
        c.drawW=double(quad.w)/65536.0; c.drawH=double(quad.h)/65536.0;
        c.clip=drawableClip();
      }
    }
  } else if(logical.op==Operation::sprite||logical.op==Operation::glyph) {
    // Retain artwork scale and decode dimensions; only raster geometry changes.
    // Preserve the 2D translation recorded by the original emitter. Never
    // reconstruct it using division/modulo of a signed linear byte offset.
    if(logical.op==Operation::sprite&&logical.mode==4) {
      if(!logical.legacyShadow||!logical.source.aliases(logical.destination)||
         logical.legacyShadowDx < -int64_t(picture_w) ||
         logical.legacyShadowDx > picture_w ||
         logical.legacyShadowDy < -int64_t(picture_h) ||
         logical.legacyShadowDy > picture_h) return false;
      // Preserve the GPU pixel-center half-tie rule, using exact rational
      // arithmetic rather than a floating point multiply/divide.
      const int ix=project_translation(int(logical.legacyShadowDx),picture_w,viewport.w);
      const int iy=project_translation(int(logical.legacyShadowDy),picture_h,viewport.h);
      if(std::abs(ix)>viewport.w||std::abs(iy)>viewport.h) return false;
      c.shadowDrawable=true; c.shadowDx=int(ix); c.shadowDy=int(iy);
    }
    ff_gpu::SceneSpriteGeometry g{};
    g.x16=quad.x; g.y16=quad.y;
    g.w=double(quad.w)/65536.0; g.h=double(quad.h)/65536.0;
    const auto sc=drawableClip();
    g.clip={sc.x,sc.y,sc.w,sc.h};
    if(!apply_scene_sprite_geometry(c,viewport,g)) return false;
    c.exactOrigin=false;
    c.exactX16=c.exactY16=0;
  } else return false;
  c.groundLock.reset();
  c.spriteCropX=c.spriteCropY=0;
  out=std::move(c);
  return true;
}

// Single indexed scene, one owning render thread/context. The caller must end
// the pass before resizing/destroying the GL context or using legacy GL paths.
// A new pass clears the scene; capture is explicit, never per command.
class GpuBackend final : public Backend {
  SurfaceView root_;
  bool active_=false;
  uint64_t sceneGeneration_=0;
  void validatePass() {
    if(!active_) throw std::logic_error("no GPU pass");
    if(sceneGeneration_!=vd_gl_scene_generation()) {
      active_=false;
      root_.storage->invalidateGpu();
      throw std::logic_error("GPU scene generation lost");
    }
    root_.validate();
    if(!root_.storage->gpuOwned())
      throw std::logic_error("GPU pass lost ownership");
  }
  void validateRoot(const SurfaceView& root) {
    if(active_ || vd_gl_scene_active())
      throw std::logic_error("GPU pass already active");
    root.validate();
    if(root.storage->gpuOwned())
      throw std::logic_error("GPU root already owned");
    const auto bounds=root.storage->bounds();
    if(root.storage->role()==Role::cpu || root.rect.x || root.rect.y ||
       root.rect.w!=bounds.w || root.rect.h!=bounds.h)
      throw std::logic_error("GPU pass requires non-CPU root");
  }
  // Legacy flags: hires=0x100; horizontal mirror is baked into the
  // definition, while bit 1 reverses row traversal at draw time.
  void sprite(const Command& c) {
    if(c.borrowedDefinition && (!vd_gl_rgb_enabled() || c.mode==4 || !c.definition.empty()))
      throw std::logic_error("invalid borrowed RGB sprite payload");
    const auto& d=c.destination;
    const auto a=c.area;
    if(c.artworkType!=0x100 || c.mode<0 || c.mode>6 ||
       c.scale<1 || c.rows<1 || a.w<=0 || a.h<=0 ||
       a.w%c.scale || a.h%c.scale || a.h/c.scale!=c.rows ||
       c.phase<0 || c.definitionMirror<0 || c.definitionMirror>1 ||
       (c.mode!=4 && !c.asset) || !c.definitionSize() || (c.mirror&~3) ||
       (vd_gl_rgb_enabled() ? ((c.mode==2||c.mode==3||c.mode==5||c.mode==6) && !c.hasRgbEffect()) :
        c.lutSize()!=size_t(c.mode==2 || c.mode==3?256:c.mode==5 || c.mode==6?65536:0)))
      throw std::logic_error("unsupported GPU sprite");
    if(!contains({0,0,d.rect.w,d.rect.h},c.clip))
      throw std::logic_error("GPU sprite clip outside view");
    const int cx=d.rect.x+c.clip.x,cy=d.rect.y+c.clip.y;
    const bool scene=c.coordinates==Coordinates::exact16;
    if(scene && ((c.mode==4 && !c.shadowDrawable) || d.rect.x || d.rect.y ||
       d.rect.w!=root_.rect.w || d.rect.h!=root_.rect.h ||
       !std::isfinite(c.drawW)||!std::isfinite(c.drawH) ||
       c.drawW<=0||c.drawH<=0 ||
       c.drawW>std::numeric_limits<float>::max() ||
       c.drawH>std::numeric_limits<float>::max()))
      throw std::logic_error("unsupported scene GPU sprite geometry");
    const double x=scene?(double(c.x16)/65536.0):double(int64_t(d.rect.x)+a.x);
    const double y=scene?(double(c.y16)/65536.0):double(int64_t(d.rect.y)+a.y);
    const double w=scene?c.drawW:a.w,h=scene?c.drawH:a.h;
    if(!c.clip.w || !c.clip.h || x>=double(cx)+c.clip.w ||
       y>=double(cy)+c.clip.h || x+w<=cx || y+h<=cy) return;
    if(!std::isfinite(float(x+w)) || !std::isfinite(float(y+h)))
      throw std::logic_error("GPU sprite projected bounds overflow");
    const bool flip=(c.mirror&2)!=0;
    if(c.mode==4) {
      if(scene) {
        if(!c.source.aliases(root_) || c.source.rect.x || c.source.rect.y ||
           c.source.rect.w!=root_.rect.w || c.source.rect.h!=root_.rect.h ||
           !vd_gl_scene_shcopy_spans(c.definitionData(),c.definitionSize(),
             a.w/c.scale,c.rows,x,y,w,h,flip,cx,cy,c.clip.w,c.clip.h,
             c.shadowDx,c.shadowDy))
          throw std::logic_error("unsupported scene GPU shadow copy");
        return;
      }
      // The GL span walker uses tightly packed root byte addresses.
      if(!c.source.aliases(root_) || root_.storage->stride()!=root_.rect.w ||
         c.source.rect.x || c.source.rect.y ||
         c.source.rect.w!=root_.rect.w || c.source.rect.h!=root_.rect.h ||
         c.legacyShadowDx < -int64_t(root_.rect.w) || c.legacyShadowDx > root_.rect.w ||
         c.legacyShadowDy < -int64_t(root_.rect.h) || c.legacyShadowDy > root_.rect.h ||
         x<std::numeric_limits<int>::min() || x>std::numeric_limits<int>::max() ||
         y<std::numeric_limits<int>::min() || y>std::numeric_limits<int>::max() ||
         !vd_gl_scene_shcopy_rle(c.definitionData(),c.definitionSize(),
           a.w/c.scale,c.rows,int(x),int(y),c.scale,flip,
           cx,cy,c.clip.w,c.clip.h,
           c.legacyShadowDy*root_.storage->stride()+c.legacyShadowDx))
        throw std::logic_error("unsupported GPU shadow copy");
      return;
    }
    const auto slot=uint64_t(c.phase)*6+uint64_t(c.definitionMirror);
    if(c.asset>std::numeric_limits<uint64_t>::max()-slot)
      throw std::logic_error("GPU asset ID overflow");
    const auto tileLut=vd_gl_rgb_enabled()?LutHandle{}:
      (c.lutResource?c.lutResource:vd_gl_tile_anonymous_lut(c.lutData(),c.lutSize()));
    if(vd_gl_tile_sprite(c.asset+slot,c.revision,c.definitionData(),c.definitionSize(),
       a.w/c.scale,c.rows,x,y+(flip?h:0),w,flip?-h:h,c.mode,c.color,
       cx,cy,c.clip.w,c.clip.h,tileLut,c.rgbEffect)) return;
    if(vd_gl_rgb_enabled()) throw std::logic_error("unsupported RGB sprite effect or atlas allocation");
    vd_gl_scene_flush_tiles();
    const auto texture=vd_gl_asset_texture(c.asset+slot,c.revision,c.definitionData(),
                                           c.definitionSize(),a.w/c.scale,c.rows);
    if(!texture)
      throw std::logic_error("GPU sprite texture unavailable: asset="+std::to_string(c.asset)+
        " phase="+std::to_string(c.phase)+" revision="+std::to_string(c.revision)+
        " width="+std::to_string(a.w/c.scale)+" rows="+std::to_string(c.rows)+
        " definition bytes="+std::to_string(c.definitionSize())+" reason="+vd_gl_asset_error());
    if(!vd_gl_scene_effect_clipped(texture,x,
       y+(flip?h:0),w,flip?-h:h,
       c.mode,c.color,c.lutData(),unsigned(c.lutSize()),
       cx,cy,c.clip.w,c.clip.h,c.lutResource))
      throw std::logic_error("GPU sprite draw failed");
  }
  void fail() {
    if(active_) end();
    else if(root_.storage) root_.storage->invalidateGpu();
    throw std::logic_error("strict GPU command failed");
  }
public:
  GpuBackend()=default;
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
  void end() {
    if(!active_) return;
    if(sceneGeneration_==vd_gl_scene_generation()) vd_gl_scene_end();
    active_=false;
    root_.storage->invalidateGpu();
  }
  // Capture while the pass owns the scene; the returned bytes are tightly
  // packed and independent of the surface stride.
  std::vector<uint8_t> capture() {
    validatePass();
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
  void execute(const Command& c) override {
    validatePass();
    try {
      c.destination.validate(); c.source.validate();
      const auto& d=c.destination;
      if(!d.aliases(root_) || (c.coordinates!=Coordinates::legacy &&
         (c.coordinates!=Coordinates::exact16 ||
          (c.op!=Operation::sprite && c.op!=Operation::glyph && c.op!=Operation::copy))))
        throw std::logic_error("unsupported GPU destination or coordinates");
      if(c.op==Operation::sprite) { sprite(c); return; }
      if(c.op==Operation::glyph) {
        const auto a=c.area;
        const bool scene=c.coordinates==Coordinates::exact16;
        if(c.scale<1 || a.w<=0 || a.h<=0 || a.w%c.scale || a.h%c.scale ||
           (c.mirror&~2) ||
           (!scene && (!contains({0,0,d.rect.w,d.rect.h},a) || !contains(c.clip,a))) ||
           (scene && (d.rect.x || d.rect.y || d.rect.w!=root_.rect.w ||
             d.rect.h!=root_.rect.h || !contains({0,0,d.rect.w,d.rect.h},c.clip) ||
             !std::isfinite(c.drawW)||!std::isfinite(c.drawH) ||
             c.drawW<=0||c.drawH<=0 ||
             c.drawW>std::numeric_limits<float>::max() ||
             c.drawH>std::numeric_limits<float>::max())) ||
           (c.packedGlyph ?
             (!vd_gl_rgb_enabled() || c.packedGlyphSize!=2*size_t(a.w/c.scale)*(a.h/c.scale)) :
             (c.coverage.size()!=size_t(a.w/c.scale)*(a.h/c.scale) ||
              c.coverage.size()>std::numeric_limits<size_t>::max()/2)))
          throw std::logic_error("invalid GPU glyph");
        const double x=scene?(double(c.x16)/65536.0):double(d.rect.x)+a.x;
        const double y=scene?(double(c.y16)/65536.0):double(d.rect.y)+a.y;
        const double w=scene?c.drawW:a.w,h=scene?c.drawH:a.h;
        if(scene && (!c.clip.w||!c.clip.h||x>=double(c.clip.x)+c.clip.w||
          y>=double(c.clip.y)+c.clip.h||x+w<=c.clip.x||y+h<=c.clip.y)) return;
        if(!std::isfinite(float(x+w))||!std::isfinite(float(y+h)))
          throw std::logic_error("GPU glyph projected bounds overflow");
        std::vector<uint8_t> pixels;
        if(!c.packedGlyph) {
          pixels.resize(c.coverage.size()*2);
          for(size_t i=0;i<c.coverage.size();++i)
            pixels[2*i+1]=c.coverage[i]?1:0;
        }
        const bool flip=(c.mirror&2)!=0;
        if(vd_gl_tile_pixels(c.packedGlyph?c.packedGlyph:pixels.data(),
           c.packedGlyph?c.packedGlyphSize:pixels.size(),a.w/c.scale,a.h/c.scale,
           x,y+(flip?h:0),w,flip?-h:h,1,int(c.color),
           scene?c.clip.x:d.rect.x+c.clip.x,scene?c.clip.y:d.rect.y+c.clip.y,
           c.clip.w,c.clip.h)) return;
        if(vd_gl_rgb_enabled()) throw std::logic_error("RGB glyph atlas allocation failed");
        vd_gl_scene_flush_tiles();
        const bool cached=a.w/c.scale<=8 && a.h/c.scale<=8;
        const auto texture=cached
          ?vd_gl_scene_cached_glyph(a.w/c.scale,a.h/c.scale,pixels.data(),pixels.size())
          :vd_gl_sprite_create(a.w/c.scale,a.h/c.scale,pixels.data());
        if(!texture) throw std::logic_error("GPU glyph upload failed");
        const int ok=scene
          ?vd_gl_scene_effect_clipped(texture,x,y+(flip?h:0),
                 w,flip?-h:h,1,c.color,nullptr,0,
                 c.clip.x,c.clip.y,c.clip.w,c.clip.h)
          :vd_gl_scene_effect(texture,x,y+(flip?h:0),
                 w,flip?-h:h,1,c.color,nullptr,0);
        if(!cached) vd_gl_sprite_free(texture);
        if(!ok) throw std::logic_error("GPU glyph draw failed");
        return;
      }
      if(c.op==Operation::copy && c.coordinates==Coordinates::exact16) {
        const auto b=c.sourceArea;
        if(c.source.aliases(root_)||!contains({0,0,c.source.rect.w,c.source.rect.h},b)||
           !contains({0,0,d.rect.w,d.rect.h},c.clip)||d.rect.x||d.rect.y||
           d.rect.w!=root_.rect.w||d.rect.h!=root_.rect.h||
           c.transparent < -1||c.transparent>255||
           !std::isfinite(c.drawW)||!std::isfinite(c.drawH)||
           c.drawW<0||c.drawH<0||
           c.drawW>std::numeric_limits<float>::max()||
           c.drawH>std::numeric_limits<float>::max())
          throw std::logic_error("invalid scene external copy");
        if(!b.w||!b.h||!c.clip.w||!c.clip.h||!c.drawW||!c.drawH) return;
        if(size_t(b.w)>std::numeric_limits<size_t>::max()/2/size_t(b.h))
          throw std::logic_error("scene copy allocation overflow");
        const auto* bytes=c.source.cpuRead();
        const auto stride=c.source.storage->stride();
        std::vector<uint8_t> pixels(size_t(b.w)*b.h*2);
        for(int y=0;y<b.h;++y) for(int x=0;x<b.w;++x) {
          const auto i=2*(size_t(y)*b.w+x);
          pixels[i]=bytes[size_t(b.y+y)*stride+b.x+x]; pixels[i+1]=1;
        }
        if(vd_gl_tile_pixels(pixels.data(),pixels.size(),b.w,b.h,
           float(double(c.x16)/65536.0),float(double(c.y16)/65536.0),float(c.drawW),float(c.drawH),10,c.transparent,
           c.clip.x,c.clip.y,c.clip.w,c.clip.h)) return;
        if(vd_gl_rgb_enabled()) throw std::logic_error("RGB external copy atlas allocation failed");
        vd_gl_scene_flush_tiles();
        const bool cached=c.cacheCopySource&&pixels.size()<=8u*1024u*1024u;
        const unsigned texture=cached
          ?vd_gl_scene_cached_copy_source(b.w,b.h,pixels.data(),pixels.size())
          :vd_gl_sprite_create(b.w,b.h,pixels.data());
        if(!texture) throw std::logic_error("scene external copy upload failed");
        const int ok=vd_gl_scene_copy_scaled(texture,float((double(c.x16)/65536.0)),
          float((double(c.y16)/65536.0)),float(c.drawW),float(c.drawH),
          c.clip.x,c.clip.y,c.clip.w,c.clip.h,c.transparent);
        if(!cached) vd_gl_sprite_free(texture);
        if(!ok) throw std::logic_error("scene external copy draw failed");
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
        if(vd_gl_tile_rectangle(x,y,a.w,a.h,c.color,{})) return;
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,c.color,nullptr);
      } else if(c.op==Operation::sampledEffect) {
        const auto& s=c.source;
        const auto b=c.sourceArea;
        if((vd_gl_rgb_enabled()?!c.hasRgbEffect():c.lutSize()!=256) || !s.aliases(root_) || b.w!=1 || b.h!=1 ||
           !contains({0,0,s.rect.w,s.rect.h},b))
          throw std::logic_error("invalid GPU sampled LUT command");
        const auto tileLut=vd_gl_rgb_enabled()?LutHandle{}:
          (c.lutResource?c.lutResource:vd_gl_tile_anonymous_lut(c.lutData(),c.lutSize()));
        if(vd_gl_tile_sampled_effect(x,y,a.w,a.h,s.rect.x+b.x,s.rect.y+b.y,tileLut,c.rgbEffect)) return;
        if(vd_gl_rgb_enabled()) throw std::logic_error("unsupported RGB sampled effect");
        ok=vd_gl_scene_sampled_effect(x,y,a.w,a.h,s.rect.x+b.x,s.rect.y+b.y,c.lutData(),c.lutResource);
      } else if(c.op==Operation::effect) {
        if(vd_gl_rgb_enabled()?!c.hasRgbEffect():c.lutSize()!=256)
          throw std::logic_error("GPU rectangle effect payload");
        const auto tileLut=vd_gl_rgb_enabled()?LutHandle{}:
          (c.lutResource?c.lutResource:vd_gl_tile_anonymous_lut(c.lutData(),c.lutSize()));
        if((tileLut||c.hasRgbEffect()) && vd_gl_tile_rectangle(x,y,a.w,a.h,0,tileLut,c.rgbEffect)) return;
        if(vd_gl_rgb_enabled()) throw std::logic_error("unsupported RGB rectangle effect");
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,0,c.lutData(),c.lutResource);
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
          if(vd_gl_tile_copy(sx,sy,x,y,a.w,a.h,c.transparent,c.copyOrder==CopyOrder::snapshot)) return;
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
          if(vd_gl_tile_pixels(pixels.data(),pixels.size(),a.w,a.h,x,y,a.w,a.h,10,c.transparent,
             x,y,a.w,a.h)) return;
          if(vd_gl_rgb_enabled()) throw std::logic_error("RGB external copy atlas allocation failed");
          vd_gl_scene_flush_tiles();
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
// explicitly drawable; only a full logical root can be captured/presented.
class SceneCommandBackend final : public Backend {
  SurfaceView logical_,drawable_;
  GpuBackend& gpu_;
  ff_gpu::RenderViewport viewport_;
  bool allowPresentationScaling_;
  void validate(const SurfaceView& view) const {
    logical_.validate(); drawable_.validate(); view.validate();
    if(!view.aliases(logical_)||!logical_.storage->gpuOwned()||
       !drawable_.storage->gpuOwned())
      throw std::logic_error("scene root ownership lost");
  }
public:
  SceneCommandBackend(SurfaceView logical,SurfaceView drawable,GpuBackend& gpu,
                       ff_gpu::RenderViewport viewport,bool allowPresentationScaling=false)
      :logical_(std::move(logical)),drawable_(std::move(drawable)),gpu_(gpu),viewport_(viewport),
       allowPresentationScaling_(allowPresentationScaling) {
    validate(logical_);
    if(logical_.aliases(drawable_)||logical_.rect.x||logical_.rect.y||
       logical_.rect.w!=logical_.storage->bounds().w||
       logical_.rect.h!=logical_.storage->bounds().h||
       drawable_.rect.x||drawable_.rect.y||drawable_.rect.w!=viewport_.w||
       drawable_.rect.h!=viewport_.h||
       drawable_.rect.w!=drawable_.storage->bounds().w||
       drawable_.rect.h!=drawable_.storage->bounds().h)
      throw std::logic_error("invalid scene roots");
  }
  void execute(const Command& c) override {
    validate(c.destination);
    Command projected(Operation::rectangle,drawable_);
    auto describe=[&](const char* reason) {
      std::ostringstream msg;
      auto rect=[&](const char* name,const Rect& a) {
        msg<<" "<<name<<"=["<<a.x<<","<<a.y<<","<<a.w<<","<<a.h<<"]";
      };
      msg<<"scene command: "<<reason<<" op="<<int(c.op)
         <<" mode="<<c.mode<<" scale="<<c.scale<<" rows="<<c.rows
         <<" artwork="<<c.artworkType<<" phase="<<c.phase
         <<" asset="<<c.asset<<" mirror="<<c.mirror
         <<" coordinates="<<int(c.coordinates)
         <<" exact="<<c.exactOrigin
         <<" origin16="<<c.exactX16<<","<<c.exactY16
         <<" shadow="<<c.legacyShadow
         <<" shadowDelta="<<c.legacyShadowDx<<","<<c.legacyShadowDy
         <<" aliases="<<c.source.aliases(c.destination)
         <<" transparent="<<c.transparent
         <<" definitionBytes="<<c.definitionSize()<<" lutBytes="<<c.lutSize();
      rect("destination",c.destination.rect); rect("source",c.source.rect);
      rect("area",c.area); rect("sourceArea",c.sourceArea); rect("clip",c.clip);
      rect("logicalRoot",logical_.rect); rect("drawableRoot",drawable_.rect);
      return msg.str();
    };
    if(!project_legacy_command(c,drawable_,viewport_,logical_.rect.w,
                                     logical_.rect.h,projected))
      throw std::logic_error(describe("projection rejected"));
    try {
      gpu_.execute(projected);
    } catch(const std::logic_error& e) {
      throw std::logic_error(describe(e.what()));
    }
  }
  void presentView(const SurfaceView& view,const unsigned* palette,int w,int h,Rect dst) override {
    validate(view);
    if(view.rect.x||view.rect.y||view.rect.w!=logical_.rect.w||
       view.rect.h!=logical_.rect.h||
       (!allowPresentationScaling_&&(dst.w!=drawable_.rect.w||dst.h!=drawable_.rect.h)))
      throw std::logic_error("scene presentation requires full root without scaling");
    gpu_.presentView(drawable_,palette,w,h,dst);
  }
  std::vector<uint8_t> captureView(const SurfaceView& view) override {
    validate(view);
    if(view.rect.x||view.rect.y||view.rect.w!=logical_.rect.w||view.rect.h!=logical_.rect.h)
      throw std::logic_error("scene capture requires full root");
    return gpu_.captureView(drawable_);
  }
};
} // namespace ff_render
