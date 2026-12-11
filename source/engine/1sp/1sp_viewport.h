#pragma once
// CPU/GPU presentation geometry, independent of SDL and simulation.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace ff_render {

struct Viewport {
  int x=0,y=0,w=0,h=0;
  int sharp=0;
  bool valid() const { return w>0 && h>0; }
};
// Drawable pixels, top-left origin, half-open rectangle; window points are
// a separate input coordinate space. Subtraction avoids signed overflow.
inline bool viewport_fits(Viewport rect,int drawable_w,int drawable_h) {
  return drawable_w>0 && drawable_h>0 && rect.valid() &&
    rect.x>=0 && rect.y>=0 && rect.w<=drawable_w && rect.h<=drawable_h &&
    rect.x<=drawable_w-rect.w && rect.y<=drawable_h-rect.h;
}
// Legacy picture = hires art grid (2 texels/world unit) times Screen::k.
// Fit uses whole multiples where possible unless fill is enabled; stretch
// changes only display aspect (6:5 vertical), never the world extent.
// Odd leftover pixels belong to the right/bottom letterbox.
inline Viewport picture_viewport(int width,int height,int out_w,int out_h,
                                 bool stretch,bool fill) {
  if(width<=0 || height<=0 || out_w<=0 || out_h<=0) return {};
  const double aspect_h=stretch?height*1.2:height;
  double scale=std::min(out_w/double(width),out_h/aspect_h);
  if(scale>=1 && !fill) scale=std::floor(scale);
  const int w=std::min(out_w,int(width*scale));
  const int h=std::min(out_h,int(aspect_h*scale));
  if(w<=0 || h<=0) return {};
  const int k=int(std::ceil(std::max(scale,aspect_h*scale/height)));
  return {(out_w-w)/2,(out_h-h)/2,w,h,
          fill&&k>=2&&(int64_t(w)!=int64_t(width)*k||int64_t(h)!=int64_t(height)*k)?k:0};
}
// Map each shared edge independently, so adjacent rectangles remain adjacent.
// Inputs are fixed-point legacy picture pixels; outputs are fixed-point scene pixels.
// Caller supplies positive dimensions and bounded picture geometry.
inline int64_t project_edge(int64_t edge16,int picture_extent,int scene_extent) {
  if(picture_extent<=0 || scene_extent<=0) return 0;
  // Quotient/remainder avoid overflow for the signed 32-bit picture pixel range.
  const int64_t q=edge16/picture_extent,r=edge16%picture_extent;
  return q*scene_extent+(r*scene_extent)/picture_extent;
}
// Half-open coverage [left,right) at pixel centers i+0.5. Both endpoints
// use ceil(edge-0.5); adjacent quads share the same boundary, including
// negative positions and exact half ties. Clamp before integer conversion.
// Floating callers must reject non-finite geometry before invoking this.
inline int pixel_center_edge(double edge,int limit) {
  if(limit<=0 || edge<=0.5) return 0;
  if(edge>=double(limit)+0.5) return limit;
  return int(std::ceil(edge-0.5));
}
// Exact signed 16.16 variant of the same coverage rule.
// Division/remainder avoids subtracting from INT64_MIN.
inline int fixed_pixel_edge(int64_t edge,int limit) {
  if(limit<=0 || edge<=32768) return 0;
  const int64_t n=edge-32768;
  const int64_t pixel=n/65536+(n%65536!=0);
  return int(std::min<int64_t>(pixel,limit));
}
// A translated destination pixel center samples floor(center + displacement).
// Exact half ties select the increasing coordinate, including negative shifts.
// Inputs are bounded integer picture displacements and positive dimensions.
inline int project_translation(int displacement,int picture_extent,int scene_extent) {
  if(picture_extent<=0 || scene_extent<=0) return 0;
  const int64_t n=int64_t(displacement)*scene_extent;
  int64_t q=n/picture_extent,r=n%picture_extent;
  if(r<0) { --q; r+=picture_extent; }
  return int(q+(2*r>=picture_extent));
}
// Ground-lock rule: the pixel whose centre the 16.16 drawable edge covers.
inline int64_t snap_edge_pixel(int64_t e16) {
  const int64_t n=e16-32768;
  return n/65536+(n%65536>0?1:0);
}
// Physical 16.16 correction for one axis. rel16 is the sprite origin relative to the
// camera, cam16 the camera, both in picture pixels; proj maps picture 16.16 to drawable
// 16.16. The result puts the origin at round(abs)-round(cam): one rule for every layer.
template<class P> inline int64_t snap_correction(P proj,int64_t rel16,int64_t cam16) {
  const int64_t absPx=snap_edge_pixel(proj(rel16+cam16));
  const int64_t camPx=snap_edge_pixel(proj(cam16));
  return (absPx-camPx)*65536-proj(rel16);
}
// When downsampling hires art to one pixel per world unit, snap its world
// anchor, not its trimmed rectangle. Odd crop offsets must retain their
// half-pixel sampling phase; rounding them separately makes attachments
// (ship weapons, exhaust, etc.) jump by a pixel relative to the body.
template<class P> inline int64_t snap_cropped_origin(P proj,int64_t rel16,int64_t cam16,int64_t crop16) {
  const int64_t absPx=snap_edge_pixel(proj(rel16-crop16+cam16));
  const int64_t camPx=snap_edge_pixel(proj(cam16));
  return (absPx-camPx)*65536+proj(crop16);
}
struct SceneQuad { int64_t x,y,w,h; };
inline SceneQuad project_quad(int64_t x,int64_t y,int64_t w,int64_t h,
                               int pw,int ph,int nw,int nh) {
  const auto l=project_edge(x,pw,nw),top=project_edge(y,ph,nh);
  return {l,top,project_edge(x+w,pw,nw)-l,project_edge(y+h,ph,nh)-top};
}
}
