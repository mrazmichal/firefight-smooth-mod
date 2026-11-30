// Visual-only coordinate transform. World coordinates are signed 16.16 units.
// Keep camera subtraction in double precision before mapping to drawable pixels.
#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>
#include "1sp_viewport.h"

namespace ff_gpu {
struct Point { double x, y; };
// Presentation-only sprite intersection against the actual Screen extent.
// Half-open edges, signed fixed-point positions; do not consult simulation
// camera bounds or object activation. Avoid overflow at extreme origins.
inline bool sprite_intersects_picture(std::int64_t x16,std::int64_t y16,
                                      int w,int h,int picture_w,int picture_h)
{
  if(w<=0||h<=0||picture_w<=0||picture_h<=0) return false;
  constexpr std::int64_t unit=65536;
  return x16<int64_t(picture_w)*unit && y16<int64_t(picture_h)*unit &&
         x16>-int64_t(w)*unit && y16>-int64_t(h)*unit;
}
struct CopyBounds { int x,y,w,h; };
// Return a conservative source rectangle in GL bottom-left coordinates.
// Keep texels at their original coordinates in the scratch texture.
inline CopyBounds effectCopyBounds(int sw,int sh,double x,double y,double w,double h,
                                   int dx,int dy) {
  if(sw<=0 || sh<=0) return {0,0,0,0};
  const double right=x+w, bottom=y+h;
  if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(right)||!std::isfinite(bottom))
    return {0,0,sw,sh};
  // Round fractional quad edges outward before applying the same one-texel
  // guard as integer geometry. The shader reads integer framebuffer texels,
  // so the conservative bounds also cover mirrored quads and half-pixel ties.
  const double l=std::max(0.0,std::floor(std::min(x,right))-1);
  const double r=std::min(double(sw),std::ceil(std::max(x,right))+1);
  const double b=std::max(0.0,double(sh)-std::ceil(std::max(y,bottom))-1);
  const double t=std::min(double(sh),double(sh)-std::floor(std::min(y,bottom))+1);
  if(l>=r || b>=t) return {0,0,0,0};
  const double sl=std::max(0.0,l+dx), sr=std::min(double(sw),r+dx);
  const double sb=std::max(0.0,b+dy), st=std::min(double(sh),t+dy);
  if(sl>=sr || sb>=st) return {0,0,0,0};
  return {int(sl),int(sb),int(sr-sl),int(st-sb)};
}
struct ViewTransform {
  std::int64_t camera_x, camera_y;
  double pixels_per_unit_x, pixels_per_unit_y;
  double origin_x, origin_y;

  Point project(std::int64_t x, std::int64_t y) const {
    return {origin_x + relative(x, camera_x) * pixels_per_unit_x,
            origin_y + relative(y, camera_y) * pixels_per_unit_y};
  }
private:
  // Unsigned subtraction avoids signed overflow and retains small differences
  // even when the absolute fixed-point coordinates exceed double precision.
  static double relative(std::int64_t a, std::int64_t b) {
    if (a >= b)
      return double(std::uint64_t(a) - std::uint64_t(b)) / 65536.0;
    return -double(std::uint64_t(b) - std::uint64_t(a)) / 65536.0;
  }
};
// Physical destination extent excludes letterbox; world extent includes widescreen
// columns. Local target coordinates start at zero; CPU Screen::k is irrelevant.
// Reject invalid dimensions before constructing a transform.
inline bool drawable_view(std::int64_t cx, std::int64_t cy,
                          int drawable_w, int drawable_h,
                          double world_w, double world_h, ViewTransform& result)
{
  if(drawable_w<=0 || drawable_h<=0 || !std::isfinite(world_w) ||
     !std::isfinite(world_h) || world_w<=0 || world_h<=0) return false;
  const double sx=drawable_w/world_w, sy=drawable_h/world_h;
  if(!std::isfinite(sx)||!std::isfinite(sy)||sx<=0||sy<=0) return false;
  result={cx,cy,sx,sy,0,0};
  return true;
}
// Native target dimensions and presentation rectangle are distinct from the
// logical picture and its original artwork scale. Letterbox stays outside
// the indexed target. The caller supplies the presentation layout in physical
// drawable pixels (never window points).
struct RenderViewport {
  int drawable_w,drawable_h;
  int x,y,w,h;
  double world_w,world_h;

  bool transform(std::int64_t cx,std::int64_t cy,ViewTransform& out) const {
    return drawable_view(cx,cy,w,h,world_w,world_h,out);
  }
};
inline bool render_viewport(int drawable_w,int drawable_h,
                            int x,int y,int w,int h,
                            int picture_w,int picture_h,int artwork_scale,
                            RenderViewport& out)
{
  if(drawable_w<=0||drawable_h<=0||x<0||y<0||w<=0||h<=0||
     w>drawable_w||h>drawable_h||x>drawable_w-w||y>drawable_h-h||
     picture_w<=0||picture_h<=0||artwork_scale<=0) return false;
  // Hires artwork has two original texels per world unit; Screen::k
  // expands the legacy picture but must not affect native projection.
  const double units=2.0*artwork_scale;
  out={drawable_w,drawable_h,x,y,w,h,picture_w/units,picture_h/units};
  return true;
}
// Map the legacy logical picture into the same physical destination used
// by presentation. Keep the local native target origin at (0,0).
// A minimized drawable has no renderable viewport.
inline bool viewport_from_world(int drawable_w,int drawable_h,
                                int x,int y,int w,int h,
                                int world_w,int world_h,RenderViewport& out)
{
  if(drawable_w<=0||drawable_h<=0||x<0||y<0||w<=0||h<=0||
     w>drawable_w||h>drawable_h||x>drawable_w-w||y>drawable_h-h||
     world_w<=0||world_h<=0) return false;
  out={drawable_w,drawable_h,x,y,w,h,double(world_w),double(world_h)};
  return true;
}
// Presentation-only world projection. The stock camera origin remains unchanged;
// center the expanded extent using fractional physical margins, not a rounded
// gather origin. Keep the original viewport for UI and device allocation.
inline bool centered_world_transform(const RenderViewport& base,int percent,
    std::int64_t cx,std::int64_t cy,ViewTransform& out)
{
  if(!std::isfinite(base.world_w)||!std::isfinite(base.world_h)||
     base.world_w<1||base.world_h<1||base.world_w>32767||base.world_h>32767||
     std::floor(base.world_w)!=base.world_w||std::floor(base.world_h)!=base.world_h)
    return false;
  const auto z=ff_render::zoom_extent(int(base.world_w),int(base.world_h),percent);
  ViewTransform next{};
  if(!z.valid()||!drawable_view(cx,cy,base.w,base.h,z.width,z.height,next))
    return false;
  next.origin_x=double(z.extraX16())/65536.0*next.pixels_per_unit_x;
  next.origin_y=double(z.extraY16())/65536.0*next.pixels_per_unit_y;
  out=next;
  return true;
}
// Native sprite geometry: position is world 16.16, extent is in world units,
// not CPU framebuffer pixels. Clipping is a separate physical scissor; never
// shrink the projected quad (that would change the artwork sampling phase).
struct DrawableQuad { double x,y,w,h; };
inline bool project_quad(const ViewTransform& view,std::int64_t x16,std::int64_t y16,
                         double world_w,double world_h,bool flip_y,DrawableQuad& out)
{
  if(!std::isfinite(world_w)||!std::isfinite(world_h)||world_w<=0||world_h<=0 ||
     !std::isfinite(view.pixels_per_unit_x)||!std::isfinite(view.pixels_per_unit_y)||
     view.pixels_per_unit_x<=0||view.pixels_per_unit_y<=0) return false;
  const auto p=view.project(x16,y16);
  const double w=world_w*view.pixels_per_unit_x,h=world_h*view.pixels_per_unit_y;
  if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.x+w)||
     !std::isfinite(p.y+h)||w<=0||h<=0) return false;
  out={p.x,flip_y?p.y+h:p.y,w,flip_y?-h:h};
  return true;
}
// Top-left, half-open logical clip mapped to a physical pixel-center scissor.
// Adjacent clips share the same rounded boundary. Clamp before converting to
// integers, including for very large finite offscreen coordinates.
inline bool drawable_scissor(int target_w,int target_h,double left,double top,
                             double right,double bottom,CopyBounds& out)
{
  if(target_w<=0||target_h<=0||!std::isfinite(left)||!std::isfinite(top)||
     !std::isfinite(right)||!std::isfinite(bottom)||right<left||bottom<top)
    return false;
  const auto edge=[](double x,int limit) {
    return int(std::max(0.0,std::min(double(limit),std::ceil(x-0.5))));
  };
  const int l=edge(left,target_w),r=edge(right,target_w);
  const int t=edge(top,target_h),b=edge(bottom,target_h);
  // Return GL bottom-left coordinates, without modifying the sprite quad.
  out={l,target_h-b,r-l,b-t};
  return true;
}
// Encode a projected sprite for the canonical fractional16 command.
// The artwork extent remains independent of the physical raster extent.
// Offsets are in original hires texels, not scaled legacy pixels.
struct NativeSpriteGeometry {
  std::int64_t x16,y16;
  double w,h;
  CopyBounds clip; // top-left physical coordinates, unlike GL scissor
};
inline bool physical_fixed16(double p,std::int64_t& out)
{
  const double scaled=std::round(p*65536.0);
  // 2^63 is exactly representable; INT64_MAX rounded to double is not.
  const double limit=9223372036854775808.0;
  if(!std::isfinite(scaled)||scaled < -limit||scaled>=limit) return false;
  out=static_cast<std::int64_t>(scaled);
  return true;
}
inline bool native_sprite_geometry(const RenderViewport& viewport,
                    std::int64_t x,std::int64_t y,std::int64_t cx,std::int64_t cy,
                    int offset_x,int offset_y,int texels_w,int texels_h,
                    double left,double top,double right,double bottom,
                    NativeSpriteGeometry& out)
{
  ViewTransform view{};
  if(!viewport.transform(cx,cy,view)||texels_w<=0||texels_h<=0) return false;
  // Add artwork anchor offsets after camera subtraction, avoiding signed
  // fixed-point overflow even near the limits of world coordinates.
  view.origin_x=offset_x*0.5*view.pixels_per_unit_x;
  view.origin_y=offset_y*0.5*view.pixels_per_unit_y;
  DrawableQuad quad{};
  if(!project_quad(view,x,y,texels_w*0.5,texels_h*0.5,false,quad)) return false;
  NativeSpriteGeometry next{};
  if(!physical_fixed16(quad.x,next.x16)||!physical_fixed16(quad.y,next.y16)) return false;
  CopyBounds scissor{};
  if(!drawable_scissor(viewport.w,viewport.h,left*view.pixels_per_unit_x,
      top*view.pixels_per_unit_y,right*view.pixels_per_unit_x,
      bottom*view.pixels_per_unit_y,scissor)) return false;
  next.w=quad.w; next.h=quad.h;
  next.clip={scissor.x,viewport.h-scissor.y-scissor.h,scissor.w,scissor.h};
  out=next;
  return true;
}
} // namespace ff_gpu
