#include "1sp_gpu_atlas.h"
#include <vector>
int main() {
  ff_gpu::Skyline p(32);
  ff_gpu::Skyline::Position pos;
  std::vector<bool> used(32*32);
  for(int i=0;i<200;++i) {
    const int w=1+i%9,h=1+(i*7)%11;
    if(!p.insert(w,h,pos)) continue;
    if(pos.x<0 || pos.y<0 || pos.x+w>32 || pos.y+h>32) return 1;
    for(int y=pos.y;y<pos.y+h;++y)
      for(int x=pos.x;x<pos.x+w;++x) {
        if(used[y*32+x]) return 2;
        used[y*32+x]=true;
      }
  }
  p.reset();
  if(p.insert(33,1,pos) || p.insert(1,0,pos)) return 3;
  if(!p.insert(32,32,pos) || pos.x || pos.y) return 4;
  if(p.insert(1,1,pos)) return 5;
  p.reset();
  if(!p.insert(32,16,pos) || !p.insert(32,16,pos) || pos.y!=16) return 6;
  return 0;
}
