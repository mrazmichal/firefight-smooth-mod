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
  const ViewTransform negative{INT64_MIN+1,INT64_MAX,65536,65536,0,0};
  const auto r=negative.project(INT64_MIN,INT64_MAX-1);
  if (r.x!=-1 || r.y!=-1) return 4;
  const ViewTransform wide{0,0,4,12,100,-20};
  const auto w=wide.project(-8192,16384);
  if (w.x!=99.5 || w.y!=-17) return 5;
  // Cross the full signed range without signed subtraction overflow.
  const ViewTransform extremes{INT64_MIN,INT64_MAX,1,1,0,0};
  const auto e=extremes.project(INT64_MAX,INT64_MIN);
  if (e.x!=281474976710656.0 || e.y!=-281474976710656.0) return 6;
  const auto a=effectCopyBounds(100,80,10,20,5,4,0,0);
  if(a.x!=9 || a.y!=55 || a.w!=7 || a.h!=6) return 7;
  const auto flip=effectCopyBounds(100,80,10,24,5,-4,0,0);
  if(flip.x!=a.x || flip.y!=a.y || flip.w!=a.w || flip.h!=a.h) return 8;
  const auto source=effectCopyBounds(100,80,10,20,5,4,-10,5);
  if(source.x!=0 || source.y!=60 || source.w!=6 || source.h!=6) return 9;
  const auto edge=effectCopyBounds(100,80,-3,78,8,5,0,0);
  if(edge.x!=0 || edge.y!=0 || edge.w!=6 || edge.h!=3) return 10;
  const auto off=effectCopyBounds(100,80,200,20,5,4,0,0);
  if(off.w || off.h) return 11;
  const auto frac=effectCopyBounds(100,80,10.25,20,5,4,0,0);
  if(frac.x || frac.y || frac.w!=100 || frac.h!=80) return 12;
  return 0;
}
