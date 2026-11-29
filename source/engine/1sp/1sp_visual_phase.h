#pragma once
// Backend-independent visual math, extracted from feature/subpixel-scrolling and R6.
// Residuals are in legacy picture pixels, not drawable pixels.
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ff_render {
struct Phase {
  int raster_camera;
  double geometry_offset;
  double sample_offset() const { return -geometry_offset; }
};
inline Phase from_raster(double exact,int raster) {
  return {raster,double(raster)-exact};
}
inline double exact_plane_camera(std::int64_t camera,int scale,double multiplier) {
  return double(scale)*multiplier*(double(camera)/65536.0);
}
inline double background_residual(double delta,int scale,int rounded,int margin) {
  const double limit=double(scale)*margin;
  return std::max(-limit,std::min(limit,-delta*scale))-rounded;
}
struct CopyRect { int sx,sy,dx,dy,w,h; };
inline CopyRect clip_copy(CopyRect r,int width,int height) {
  using I=std::int64_t;
  I l=std::max({I(0),-I(r.sx),-I(r.dx)}), t=std::max({I(0),-I(r.sy),-I(r.dy)});
  I right=std::min({I(r.w),I(width)-r.sx,I(width)-r.dx});
  I bottom=std::min({I(r.h),I(height)-r.sy,I(height)-r.dy});
  if(right<=l || bottom<=t) return {};
  return {int(r.sx+l),int(r.sy+t),int(r.dx+l),int(r.dy+t),int(right-l),int(bottom-t)};
}
}
