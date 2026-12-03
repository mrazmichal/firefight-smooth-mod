#include "1sp_gpu_cache.h"
#include <cstring>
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
  if(!cache.failure() || std::strcmp(cache.failure(),"sprite cache byte budget exhausted") || cache.budget()!=2) return 28;
  if (cache.get(1,2,data,sizeof(data),1,1) != 2 || freed!=1) return 4;
  cache.abandon();
  if (freed!=1 || cache.bytes()!=0) return 5;
  if (cache.get(1,2,data,sizeof(data),1,1)!=3) return 6;
  cache.clear();
  if (freed!=2 || cache.bytes()!=0) return 7;
  reject_upload=true;
  if (cache.get(3,1,data,sizeof(data),1,1) || cache.bytes()!=0) return 8;
  if(!cache.failure() || std::strcmp(cache.failure(),"sprite texture creation failed")) return 29;
  reject_upload=false;
  if (cache.get(3,1,data,sizeof(data),1,1)!=4 || cache.failure()) return 9;
  // Invalidation must release exactly once and allow re-upload of the same revision.
  cache.invalidate(3);
  cache.invalidate(3);
  if (freed!=3 || cache.bytes()!=0) return 10;
  if (cache.get(3,1,data,sizeof(data),1,1)!=5) return 11;
  // Failed revision replacement must not return stale texture data.
  if (cache.get(3,2,data,1,1,1) || cache.bytes()!=0 || freed!=4) return 12;
  if(!cache.failure() || std::strcmp(cache.failure(),"sprite definition decode failed")) return 30;
  if (cache.get(3,2,data,sizeof(data),1,1)!=6 || cache.failure()) return 13;
  cache.clear();
  cache.clear();
  if (freed!=5 || cache.bytes()!=0) return 14;
  ff_gpu::SpriteCache disabled(2,nullptr,release);
  if(disabled.get(1,1,data,sizeof(data),1,1)!=0) return 15;
  // Immediate-use cache: a hit refreshes recency, budget stays bounded.
  ff_gpu::SpriteCache lru(4,upload,release,true);
  const auto first=lru.get(10,1,data,sizeof(data),1,1);
  const auto second=lru.get(11,1,data,sizeof(data),1,1);
  if(!first || !second || lru.get(10,1,data,sizeof(data),1,1)!=first) return 31;
  const auto before=freed;
  if(lru.get(12,1,data,1,1,1) || freed!=before || lru.bytes()!=4) return 32;
  if(lru.get(12,1,data,sizeof(data),3,1) || freed!=before) return 33;
  if(!lru.get(12,1,data,sizeof(data),1,1) || freed!=before+1 || lru.bytes()!=4) return 34;
  if(lru.get(10,1,data,sizeof(data),1,1)!=first) return 35;
  if(lru.get(11,1,data,sizeof(data),1,1)==second || freed!=before+2 || lru.bytes()!=4) return 36;
  lru.clear();
  if(lru.bytes() || freed!=before+4) return 37;
  return 0;
}
