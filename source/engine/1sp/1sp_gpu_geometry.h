// Visual-only coordinate transform. World coordinates are signed 16.16 units.
// Keep camera subtraction in double precision before mapping to drawable pixels.
#pragma once
#include <cstdint>

namespace ff_gpu {
struct Point { double x, y; };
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
// The destination rectangle is the existing presentation layout in drawable
// pixels, not window points. Its dimensions already include fill/4:3 policy.
// The caller supplies the world extent of the entire visible picture (including
// widescreen columns). Do not multiply by the CPU framebuffer scale again.
inline ViewTransform drawable_view(std::int64_t cx, std::int64_t cy,
                                   int drawable_w, int drawable_h,
                                   double world_w, double world_h)
{
  return {cx, cy, drawable_w / world_w, drawable_h / world_h, 0, 0};
}
} // namespace ff_gpu
