#include "1sp_gpu_cache.h"
static unsigned created, freed;
static bool reject_upload;
static unsigned upload(int w,int h,const unsigned char* p) {
  if (w != 1 || h != 1 || p[0] != 0 || p[1] != 1) return 0;
  if (reject_upload) return 0;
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
  if (freed!=2 || cache.bytes()!=0) return 7;
  reject_upload=true;
  if (cache.get(3,1,data,sizeof(data),1,1) || cache.bytes()!=0) return 8;
  reject_upload=false;
  if (cache.get(3,1,data,sizeof(data),1,1)!=4) return 9;
  // Invalidation must release exactly once and allow re-upload of the same revision.
  cache.invalidate(3);
  cache.invalidate(3);
  if (freed!=3 || cache.bytes()!=0) return 10;
  if (cache.get(3,1,data,sizeof(data),1,1)!=5) return 11;
  // Failed revision replacement must not return stale texture data.
  if (cache.get(3,2,data,1,1,1) || cache.bytes()!=0 || freed!=4) return 12;
  if (cache.get(3,2,data,sizeof(data),1,1)!=6) return 13;
  cache.clear();
  cache.clear();
  if (freed!=5 || cache.bytes()!=0) return 14;
  ff_gpu::SpriteCache disabled(2,nullptr,release);
  return disabled.get(1,1,data,sizeof(data),1,1)==0 ? 0 : 15;
}
