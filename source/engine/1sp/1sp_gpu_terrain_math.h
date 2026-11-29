// R6 visual-only projection and clipped copy planning, independent of GL.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ff_gpu {
inline double background_residual(double delta,int pixels_per_unit,int rounded,int margin)
{
  const double limit=double(pixels_per_unit)*margin;
  return std::max(-limit,std::min(limit,-delta*pixels_per_unit))-rounded;
}
struct CopyRect { int sx,sy,dx,dy,w,h; };
// Clip both ends together, preserving source/destination correspondence.
inline CopyRect clip_copy(CopyRect r,int width,int height)
{
  using I=std::int64_t;
  I l=std::max({I(0),-I(r.sx),-I(r.dx)}), t=std::max({I(0),-I(r.sy),-I(r.dy)});
  I right=std::min({I(r.w),I(width)-r.sx,I(width)-r.dx});
  I bottom=std::min({I(r.h),I(height)-r.sy,I(height)-r.dy});
  if(right<=l || bottom<=t) return {};
  return {int(r.sx+l),int(r.sy+t),int(r.dx+l),int(r.dy+t),int(right-l),int(bottom-t)};
}
}
