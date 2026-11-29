#include "1sp_gpu_geometry.h"
#include <cmath>
#include <iostream>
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
  return 0;
}
