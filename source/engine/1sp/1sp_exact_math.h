#pragma once
// Backend-independent visual math for exact (16.16) positions.
// Residuals are in legacy picture pixels, not drawable pixels.
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ff_render {
// Exact picture-pixel shift relative to a legacy integer gather anchor.
// Inputs are bounded game coordinates, in world 16.16 except the anchors.
inline std::int64_t object_origin_fixed(std::int64_t position,std::int64_t camera,
                                        int scale,int anchor,int gather_camera) {
  return std::int64_t(scale)*(position-camera-
    (std::int64_t(anchor)-gather_camera)*65536);
}
// Restore the exact picture origin from an already shifted raster anchor.
// The residual is already scaled to picture pixels; never multiply by k again.
inline std::int64_t exact_picture_origin(int raster,int rounded,
                                        std::int64_t exact,bool reversed=false) {
  const auto correction=exact-std::int64_t(rounded)*65536;
  return std::int64_t(raster)*65536+(reversed?-correction:correction);
}
inline double exact_plane_camera(std::int64_t camera,int scale,double multiplier) {
  return double(scale)*multiplier*(double(camera)/65536.0);
}
// The raster camera rounds once per axis and layer from the exact camera.
inline int plane_camera_pixels(std::int64_t camera,int scale,double multiplier) {
  return static_cast<int>(std::ceil(exact_plane_camera(camera,scale,multiplier)));
}
// Preserve the scene terrain emitter's legacy fixed-point quantization:
// truncate the exact camera in fixed units BEFORE subtracting the gather
// origin. Using round(residual*65536) instead can shift coverage by one LSB.
// The camera and gather origin are bounded game coordinates.
inline std::int64_t terrain_origin_fixed(std::int64_t camera,int scale,
                                         double multiplier,int gather_origin) {
  return std::int64_t(scale)*std::int64_t(gather_origin)*65536-
         static_cast<std::int64_t>(exact_plane_camera(camera,scale,multiplier)*65536.0);
}
// Convert a bounded geometry residual to signed 16.16 picture pixels.
inline std::int64_t residual_fixed(double residual) {
  return static_cast<std::int64_t>(std::round(residual*65536.0));
}
// Normalize a scene periodic anchor using the exact fixed-point shift,
// including shifts spanning more than one period. Game coordinates are bounded.
inline int wrap_fixed_anchor(int anchor,int period,int scale,std::int64_t shift) {
  if(period<=0 || scale<=0) return anchor;
  const std::int64_t unit=std::int64_t(scale)*65536;
  const std::int64_t span=unit*period;
  const std::int64_t pos=std::int64_t(anchor)*unit+shift;
  auto turns=pos/span;
  if(pos%span<0) --turns;
  return int(std::int64_t(anchor)-turns*period);
}
// Interpolate backwards from the current tick using its actual displacement.
// A respawn supplies zero displacement; wrap only the visual anchor.
inline double weather_anchor(int current,int displacement,double alpha,int period) {
  const double v=double(current)-(1.0-std::max(0.0,std::min(1.0,alpha)))*displacement;
  return period>0?v-std::floor(v/period)*period:v;
}
// Predict the next known weather step, with the exact render camera relative
// to the integer camera stored by the weather simulation. No tick of latency.
inline double weather_predict_anchor(int current,int next_velocity,double alpha,
                                     double camera_delta,int period) {
  const double v=double(current)+std::max(0.0,std::min(1.0,alpha))*next_velocity-camera_delta;
  return period>0?v-std::floor(v/period)*period:v;
}
// Enumerate periodic visual copies intersecting a half-open interval.
// The original simulation particle and its period are never modified.
template<class F> inline void weather_repeats(double anchor,int period,double low,double high,F emit) {
  if(period<=0||!std::isfinite(anchor)||!std::isfinite(low)||!std::isfinite(high)||high<=low) return;
  const double first=anchor+std::ceil((low-anchor)/period)*period;
  for(double v=first;v<high;v+=period) emit(v);
}
// Enumerate one-world-unit weather dots in exact art-grid 16.16 units.
// Quantize the anchor once before wrapping; all copies have identical phase.
// A dot touching a boundary without overlapping it is not emitted.
template<class F> inline void weather_dot_repeats(double anchor,int period,int margin,int scale,F emit) {
  if(period<=0||margin<0||scale<=0||!std::isfinite(anchor)) return;
  const std::int64_t unit=std::int64_t(scale)*65536;
  const std::int64_t span=std::int64_t(period)*unit;
  const std::int64_t low=-std::int64_t(margin)*unit;
  const std::int64_t high=(std::int64_t(period)+margin)*unit;
  auto v=residual_fixed(anchor*scale)%span;
  if(v<0) v+=span;
  while(v-unit>=low) v-=span;
  while(v+unit<=low) v+=span;
  for(;v<high;v+=span) emit(v);
}
// Enumerate periodic background copies covering [0, extent). The source
// offset is camera-relative, and may be negative or span many periods.
template<class F> inline void background_repeats(int offset,int period,int extent,F emit) {
  if(period<=0||extent<=0) return;
  std::int64_t first=offset%period;
  if(first<0) first+=period;
  for(std::int64_t v=first;v>-std::int64_t(extent);v-=period) emit(int(v));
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
