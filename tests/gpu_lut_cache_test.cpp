#include "1sp_gpu_lut_cache.h"
#include <array>
#include <iostream>

int main() {
  using namespace ff_render;
  std::array<std::uint8_t,256> a{},b{};
  a[7]=19; b[7]=33;
  LutState sa,sb,sc;
  sa.identify(1);
  auto av=sa.view(a.data(),a.size());
  auto bv=sb.view(b.data(),b.size());
  if(av!=sa.view(a.data(),a.size()) || av->id!=1 || bv->id==av->id) return 1;
  ff_gpu::LutAtlasCache<3> cache;
  auto ar=cache.resolve(av),br=cache.resolve(bv);
  if(!ar.row || !br.row || ar.row==br.row || !ar.upload || !br.upload) return 2;
  for(int i=0;i<1000;++i)
    if(cache.resolve(av).upload || cache.resolve(bv).upload) return 3;
  sa.changed(); a[7]=41;
  auto av2=sa.view(a.data(),a.size());
  if(av2->id!=av->id || av2->revision==av->revision || av->bytes[7]!=19 || av2->bytes[7]!=41) return 4;
  auto updated=cache.resolve(av2);
  if(updated.row!=ar.row || !updated.upload || cache.resolve(av2).upload) return 5;
  auto cv=sc.view(a.data(),a.size());
  if(cache.resolve(cv).row!=0 || !cache.resolve(cv).upload) return 6;
  bv.reset(); sb.changed();
  auto cr=cache.resolve(cv);
  if(cr.row!=br.row || !cr.upload || cache.resolve(cv).upload) return 7;
  LutState copy=sa;
  auto copied=copy.view(a.data(),a.size());
  if(copied->id==av2->id) return 8;
  auto cv2=copy.view(a.data(),a.size());
  copy=sa;
  auto cv3=copy.view(a.data(),a.size());
  if(cv3->id!=cv2->id || cv3->revision==cv2->revision) return 9;
  cache.clear();
  if(cache.resident()!=0 || !cache.resolve(av2).upload) return 10;
  LutState recreated;
  recreated.identify(1);
  auto fresh=recreated.view(b.data(),b.size());
  if(fresh->revision==av2->revision || !cache.resolve(fresh).upload) return 11;
  std::cout<<"LUT cache OK\n";
}
