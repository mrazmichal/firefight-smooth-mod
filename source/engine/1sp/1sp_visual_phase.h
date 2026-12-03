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
// Native GPU origins arrive as exact fractional16 positions. GL covers the
// pixel whose centre lies inside the quad (round), while the CPU path floors
// the origin in picture pixels. Floor in physical drawable pixels (x16 is
// already physical; ppu converts if given picture units) to match the CPU.
inline double snap_floor_physical(std::int64_t x16,double ppu=1.0) {
  return std::floor(double(x16)*ppu/65536.0);
}
inline double exact_plane_camera(std::int64_t camera,int scale,double multiplier) {
  return double(scale)*multiplier*(double(camera)/65536.0);
}
// The raster camera rounds once per axis and layer from the exact camera.
inline int plane_camera_pixels(std::int64_t camera,int scale,double multiplier) {
  return static_cast<int>(std::ceil(exact_plane_camera(camera,scale,multiplier)));
}
inline double background_residual(double delta,int scale,int rounded,int margin) {
  const double limit=double(scale)*margin;
  return std::max(-limit,std::min(limit,-delta*scale))-rounded;
}
// Preserve the native terrain emitter's legacy fixed-point quantization:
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
inline double parallax_residual(double delta,int scale,double velocity,int rounded) {
  return -double(scale)*velocity*delta-rounded;
}
// Normalize the exact displayed anchor rather than its rounded proxy.
inline int wrap_visual_anchor(int anchor,int period,int scale,int rounded,double residual) {
  if(period<=0 || scale<=0) return anchor;
  const double position=double(anchor)+(double(rounded)+residual)/scale;
  return anchor-int(std::floor(position/period))*period;
}
// Normalize a native periodic anchor using the exact fixed-point shift,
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
// Partition an expanded picture axis into non-overlapping clips. Each
// clip samples the stock mask at source (top-down picture pixels).
// Edge blocks preserve the legacy dither reflection, even at half-unit joins.
template<class F> inline void night_axis_clips(int extent,int stock,int start,int block,F emit) {
  if(block<=0||stock<5*block||start<0||extent<stock||start>extent-stock) return;
  emit(start,0,stock);
  for(int end=start,d=0;end>0;++d) {
    const int len=std::min(block,end);
    emit(end-len,night_edge_column(d)*block+block-len,len);
    end-=len;
  }
  for(int pos=start+stock,d=0;pos<extent;++d) {
    const int len=std::min(block,extent-pos);
    emit(pos,stock-(night_edge_column(d)+1)*block,len);
    pos+=len;
  }
}
// All conditions are supplied by the game; this policy never reads live state.
struct PredictionEligibility {
  bool requested=false, timed=false, consecutive=false, local_ship=false;
  bool focused=false, demo=false, network=false, paused=false, menu=false;
  bool supported_motion=false;
  bool transitioning=false;
  double elapsed=0, tick_duration=0;
};
// Only the two input modes with non-consuming live snapshots are supported.
inline bool prediction_input_supported(int device,bool ignored,bool net_message) {
  return (device==0 || device==1) && !ignored && !net_message;
}
inline bool prediction_allowed(const PredictionEligibility& p) {
  return p.requested && p.timed && p.consecutive && p.local_ship && p.focused &&
    !p.demo && !p.network && !p.paused && !p.menu && !p.transitioning && p.supported_motion &&
    std::isfinite(p.elapsed) && std::isfinite(p.tick_duration) &&
    p.tick_duration>0 && p.elapsed>=0 && p.elapsed<=p.tick_duration;
}
inline double prediction_fraction(double elapsed,double tick_duration) {
  if(!std::isfinite(elapsed)||!std::isfinite(tick_duration)||tick_duration<=0) return 0;
  return std::max(0.0,std::min(1.0,elapsed/tick_duration));
}
// Positions are signed 16.16 world units; the same fraction is used for camera and ship.
inline std::int64_t prediction_position(std::int64_t origin,std::int64_t endpoint,double fraction) {
  if(!std::isfinite(fraction)||fraction<=0) return origin;
  if(fraction>=1) return endpoint;
  // Fixed-point world coordinates are bounded by the game's signed integer positions.
  return origin+static_cast<std::int64_t>((double(endpoint)-double(origin))*fraction);
}
// Interpolate the ship and its camera-relative offset, then derive the camera.
// Common motion is quantized once, so it cannot change the relative position.
// Match Turn::sub_angle at the half-turn tie and the legacy sprite direction rounding.
inline int prediction_heading(int from,int to,int period,double fraction) {
  if(period<=0 || !std::isfinite(fraction) || fraction<=0) return from;
  if(fraction>=1) return to;
  int delta=to-from;
  if(delta>period/2) delta-=period;
  if(delta<-period/2) delta+=period;
  return (from+static_cast<int>(delta*fraction)+period)%period;
}
inline int prediction_sprite_phase(int heading,int first,int dirs,int period) {
  const int a=(heading+period/dirs/2)%period;
  return first+int((std::int64_t(a)*((std::int64_t(dirs)<<16)/period))>>16);
}
struct PredictionAxis { std::int64_t ship,camera; };
inline std::int64_t linear_prediction_endpoint(std::int64_t previous,std::int64_t current) {
  return current+(current-previous);
}
inline PredictionAxis prediction_axis(std::int64_t ship,std::int64_t camera,
                                      std::int64_t target_ship,std::int64_t target_camera,double fraction) {
  const auto pos=prediction_position(ship,target_ship,fraction);
  const auto offset=prediction_position(ship-camera,target_ship-target_camera,fraction);
  return {pos,pos-offset};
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
