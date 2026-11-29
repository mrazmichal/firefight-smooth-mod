#include "1sp_gpu_geometry.h"
#include <cmath>
#include <iostream>
#include <initializer_list>
int main()
{
  using namespace ff_gpu;
  // At 8 drawable pixels per world unit, a quarter unit moves two pixels.
  const ViewTransform view{65536, -65536, 8, 8, 10, 20};
  const auto p = view.project(65536 + 16384, -65536 - 8192);
  if (p.x != 12 || p.y != 19) return 1;
  const ViewTransform moved{65536 + 4096, -65536, 8, 8, 10, 20};
  if (moved.project(65536 + 16384, -65536).x != 11.5) return 2;
  const ViewTransform large{INT64_MAX - 1, INT64_MIN, 65536, 65536, 0, 0};
  const auto q = large.project(INT64_MAX, INT64_MIN + 1);
  if (q.x != 1 || q.y != 1) return 3;
  // 16:9 visible world at 1080p, 1440p, and 4K. One artwork texel
  // is half a world unit; a quarter texel is one eighth of a unit.
  for (int h : {1080, 1440, 2160}) {
    const int w = h * 16 / 9;
    const auto native = drawable_view(0, 0, w, h, 320.0 * 10 / 9, 200);
    const auto a = native.project(0, 0);
    const auto b = native.project(8192, 8192);
    if (b.x <= a.x || b.y <= a.y) return 4;
    if (native.project(0, 0).x != a.x) return 5;
    const auto moved = drawable_view(8192, 8192, w, h, 320.0 * 10 / 9, 200);
    if (moved.project(8192, 8192).x != a.x ||
        moved.project(8192, 8192).y != a.y) return 6;
    if (moved.project(0, 0).x != -b.x) return 7;
  }
  const auto noninteger = drawable_view(0, 0, 1001, 701, 320, 200);
  if (std::abs(noninteger.project(32768, 32768).x - 1001.0/640) > 1e-12)
    return 8;
  return 0;
}
