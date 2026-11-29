#ifndef FF_1SP_SUBPIXEL_H
#define FF_1SP_SUBPIXEL_H

// Pure render-side primitives. No simulation, GL or SDL dependencies.
#include <cmath>
#include <cstdint>

namespace ff_subpixel {
struct Phase {
  int raster_camera;
  double geometry_offset;
  double sample_offset() const { return -geometry_offset; }
};

// Pass the actual rounded camera used by the legacy rasterizer.
inline Phase from_raster(double exact, int raster) {
  return {raster, static_cast<double>(raster)-exact};
}

inline Phase plane_phase(std::int64_t camera_fixed, int pixels_per_unit, double multiplier) {
  const double exact = static_cast<double>(camera_fixed)/65536.0* pixels_per_unit*multiplier;
  return from_raster(exact, static_cast<int>(std::ceil(exact)));
}

enum class Operation { uncovered, opaque, source_tool, destination_tool, transparency70, transparency30 };

// Table pointers are the original byte tables. Caller owns their lifetime.
// Uncovered is distinct from palette index 0 (which may be an opaque color).
inline std::uint8_t apply(Operation op, std::uint8_t src, std::uint8_t dst,
                          const std::uint8_t* table = nullptr) {
  switch (op) {
    case Operation::opaque: return src;
    case Operation::source_tool: return table[src];
    case Operation::destination_tool: return table[dst];
    case Operation::transparency70: return table[static_cast<unsigned>(src)*256u+dst];
    case Operation::transparency30: return table[static_cast<unsigned>(dst)*256u+src];
    case Operation::uncovered: return dst;
  }
  return dst;
}
struct RGB { double r,g,b; };
inline RGB mix(RGB a, RGB b, double f) {
  return {a.r+(b.r-a.r)*f,a.g+(b.g-a.g)*f,a.b+(b.b-a.b)*f};
}
inline RGB bilinear(RGB a, RGB b, RGB c, RGB d, double x, double y) {
  return mix(mix(a,b,x),mix(c,d,x),y);
}
} // namespace ff_subpixel
#endif
