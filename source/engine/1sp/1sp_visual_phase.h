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
// Convert a bounded geometry residual to signed 16.16 picture pixels.
inline std::int64_t residual_fixed(double residual) {
  return static_cast<std::int64_t>(std::round(residual*65536.0));
}
inline double parallax_residual(double delta,int scale,double velocity,int rounded) {
  return -double(scale)*velocity*delta-rounded;
}
// Normalize the exact displayed anchor rather than its rounded proxy.
inline int wrap_visual_anchor(int anchor,int period,int scale,int rounded,double residual) {
  if(period<=0 || scale<=0) return anchor;
  const double position=double(anchor)+(double(rounded)+residual)/scale;
  return anchor-int(std::floor(position/period))*period;
}
// Interpolate backwards from the current tick using its actual displacement.
// A respawn supplies zero displacement; wrap only the visual anchor.
inline double weather_anchor(int current,int displacement,double alpha,int period) {
  const double v=double(current)-(1.0-std::max(0.0,std::min(1.0,alpha)))*displacement;
  return period>0?v-std::floor(v/period)*period:v;
}
// Mirror the three interior columns next to the dithered night mask edge.
// Distance zero is the join; subsequent distances repeat 1,2,3,4,3,2.
inline int night_edge_column(int distance) {
  if(distance<=0) return 0;
  const int phase=(distance-1)%6;
  return 1+(phase<=3?phase:6-phase);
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
