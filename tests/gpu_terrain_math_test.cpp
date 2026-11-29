#include "1sp_gpu_terrain_math.h"
#include <cmath>
using namespace ff_gpu;
int main()
{
  for(int k=1;k<=4;++k) {
    for(int i=-64;i<=64;++i) {
      double delta=i/16.0; int s=2*k;
      int rounded=-int(std::ceil(delta*s));
      if(std::abs(rounded+background_residual(delta,s,rounded,16)+delta*s)>1e-9) return 1;
    }
    if(background_residual(100,2*k,-32*k,16)!=0) return 2;
  }
  auto a=clip_copy({0,0,2,3,8,8},10,10);
  if(a.sx!=0||a.sy!=0||a.dx!=2||a.dy!=3||a.w!=8||a.h!=7) return 3;
  auto b=clip_copy({-2,1,1,-3,10,10},12,12);
  if(b.sx!=0||b.sy!=4||b.dx!=3||b.dy!=0||b.w!=8||b.h!=7) return 4;
  if(clip_copy({0,0,20,0,2,2},10,10).w) return 5;
  return 0;
}
