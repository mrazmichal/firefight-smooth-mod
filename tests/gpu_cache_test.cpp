#include "1sp_gpu_cache.h"
static unsigned created, freed;
static unsigned upload(int w,int h,const unsigned char* p) {
  if (w != 1 || h != 1 || p[0] != 0 || p[1] != 1) return 0;
  return ++created;
}
static void release(unsigned) { ++freed; }
int main() {
  const unsigned char data[] = {7,0,1,0,0,0,1,0,0,255,255};
  ff_gpu::SpriteCache cache(2,upload,release);
  if (cache.get(1,1,data,sizeof(data),1,1) != 1) return 1;
  if (cache.get(1,1,data,sizeof(data),1,1) != 1 || created != 1) return 2;
  if (cache.get(2,1,data,sizeof(data),1,1) || cache.bytes()!=2) return 3;
  if (cache.get(1,2,data,sizeof(data),1,1) != 2 || freed!=1) return 4;
  cache.abandon();
  if (freed!=1 || cache.bytes()!=0) return 5;
  if (cache.get(1,2,data,sizeof(data),1,1)!=3) return 6;
  cache.clear();
  return freed==2 && cache.bytes()==0 ? 0 : 7;
}
