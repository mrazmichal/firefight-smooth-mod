// Visual-only coordinate transform. World coordinates are signed 16.16 units.
// Keep camera subtraction in double precision before mapping to drawable pixels.
#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace ff_gpu {
struct Point { double x, y; };
struct CopyBounds { int x,y,w,h; };
// Return a conservative source rectangle in GL bottom-left coordinates.
// Keep texels at their original coordinates in the scratch texture.
inline CopyBounds effectCopyBounds(int sw,int sh,double x,double y,double w,double h,
                                   int dx,int dy) {
  if(sw<=0 || sh<=0) return {0,0,0,0};
  const double right=x+w, bottom=y+h;
  if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(right)||!std::isfinite(bottom))
    return {0,0,sw,sh};
  // Fractional geometry retains the original full snapshot until validated.
  if(std::floor(x)!=x || std::floor(y)!=y ||
     std::floor(right)!=right || std::floor(bottom)!=bottom)
    return {0,0,sw,sh};
  // Include one guard texel for floating-point viewport transformation.
  const double l=std::max(0.0,x-1), r=std::min(double(sw),right+1);
  const double b=std::max(0.0,double(sh)-std::max(y,bottom)-1);
  const double t=std::min(double(sh),double(sh)-std::min(y,bottom)+1);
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
// Physical drawable rectangle (without letterbox), not window/CSS pixels.
// World extent includes widescreen/zoom; artwork scale is not applied again.
inline ViewTransform drawable_view(std::int64_t cx,std::int64_t cy,
                                   int drawable_w,int drawable_h,
                                   double world_w,double world_h)
{
  return {cx,cy,drawable_w/world_w,drawable_h/world_h,0,0};
}
} // namespace ff_gpu
