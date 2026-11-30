#include "../source/engine/1sp/1sp_gpu_atlas.h"
#include "../source/engine/1sp/1sp_gpu_batch.h"
#include <chrono>
#include <cstdio>
#include <vector>
using namespace ff_gpu;
static unsigned creates=0, releases=0, writes=0;
static unsigned create(int w,int h) { return w==2&&h==2?++creates:0; }
static bool upload(unsigned texture,int x,int y,int w,int h,const unsigned char* p) {
  if(!texture||x<0||y<0||x+w>2||y+h>2||w!=1||h!=1||p[0]!=0||p[1]!=1) return false;
  ++writes; return true;
}
static void release(unsigned) { ++releases; }
int main() {
  AtlasAllocator a(64,32,2048);
  AtlasAllocator::Handle h,j,k;
  if (a.side()!=32 || !a.allocate(16,32,h) || !a.pin(h) ||
      !a.allocate(16,32,j) || a.allocate(1,1,k) ||
      !a.release(h) || !a.allocate(32,32,k) || a.valid(h) ||
      !a.valid(k) || a.bytes()!=2048 || a.allocate(33,1,j)) return 1;
  const unsigned char def[]={7,0,1,0,0,0,1,0,0,255,255};
  {
    PackedSpriteCache cache(2,2,8,create,upload,release);
    PackedSpriteCache::Handle first, other;
    if(!cache.get(1,1,def,sizeof(def),1,1,first)||
       !cache.get(1,1,def,sizeof(def),1,1,other)||
       cache.hits()!=1||cache.uploads()!=1||writes!=1||!cache.pin(first)) return 4;
    for(unsigned id=2;id<=4;++id)
      if(!cache.get(id,1,def,sizeof(def),1,1,other)) return 5;
    if(cache.get(5,1,def,sizeof(def),1,1,other)||!cache.release(first)) return 6;
    if(!cache.get(5,1,def,sizeof(def),1,1,other)||cache.texture(first)||
       !cache.texture(other)||creates!=1||writes!=5) return 7;
    cache.abandon();
    if(cache.texture(other)||cache.bytes()||cache.pin(other)||
       cache.get(6,1,def,sizeof(def),1,1,first)||releases) return 8;
  }
  if(releases) return 9;
  {
    PackedSpriteCache cache(2,2,8,create,upload,release);
    PackedSpriteCache::Handle h;
    if(!cache.get(1,1,def,sizeof(def),1,1,h)) return 10;
  }
  if(releases!=1) return 11;
  // Explicit asset invalidation must force a fresh upload even when the
  // revision is unchanged. Existing pinned commands retain their texels.
  {
    const auto before_writes=writes, before_releases=releases;
    PackedSpriteCache cache(2,2,8,create,upload,release);
    PackedSpriteCache::Handle old, fresh, hit, failed;
    if(!cache.get(42,1,def,sizeof(def),1,1,old)||!cache.pin(old)) return 12;
    cache.invalidate(42);
    cache.invalidate(42);
    if(!cache.get(42,1,def,sizeof(def),1,1,fresh)||
       cache.uploads()!=2||writes!=before_writes+2||
       !cache.texture(old)||fresh.page!=old.page||
       (fresh.x==old.x&&fresh.y==old.y)||releases!=before_releases) return 13;
    if(cache.get(42,2,def,1,1,1,failed)||failed.generation||
       cache.uploads()!=2||writes!=before_writes+2) return 14;
    if(!cache.get(42,1,def,sizeof(def),1,1,hit)||
       hit.x!=fresh.x||hit.y!=fresh.y||cache.hits()!=1||
       !cache.release(old)) return 15;
    cache.clear();
    if(cache.texture(old)||cache.texture(fresh)||cache.bytes()||
       releases!=before_releases+1) return 16;
  }
  std::vector<BatchKey> keys={{1,false},{1,false},{1,true},{1,false},{2,false}};
  std::vector<std::size_t> sizes;
  contiguous_batches(keys.size(),[&](std::size_t i){return keys[i];},
    [&](std::size_t begin,std::size_t count){
      if (begin+count<=keys.size()) sizes.push_back(count);
    });
  if (sizes!=std::vector<std::size_t>{2,1,1,1}) return 2;
  // Exhaust every stream of up to six commands: two sprite states and
  // three destination-dependent barriers (LUT, shadow, copy).
  for(std::size_t length=0, combinations=1;length<=6;++length,combinations*=5)
    for(std::size_t encoded=0;encoded<combinations;++encoded) {
      std::vector<BatchKey> stream;
      auto value=encoded;
      for(std::size_t i=0;i<length;++i,value/=5) {
        const auto op=value%5;
        stream.push_back({op<2?op:0,op>=2});
      }
      std::size_t cursor=0, submissions=0, expected=0;
      for(std::size_t i=0;i<length;++i)
        if(i==0||stream[i].barrier||stream[i-1].barrier||
           stream[i].state!=stream[i-1].state) ++expected;
      bool valid=true;
      contiguous_batches(length,[&](std::size_t i){return stream[i];},
        [&](std::size_t begin,std::size_t count){
          if(begin!=cursor||!count||begin>length||count>length-begin) {valid=false; return;}
          for(std::size_t i=begin;i<begin+count;++i)
            if((count>1&&stream[i].barrier)||stream[i].state!=stream[begin].state) valid=false;
          cursor+=count; ++submissions;
        });
      if(!valid||cursor!=length||submissions!=expected) return 17;
    }
  std::puts("19531 batch streams passed");
  keys.assign(100000,{1,false});
  for (std::size_t i=0;i<keys.size();i+=100) keys[i].barrier=true;
  std::size_t batches=0,commands=0;
  const auto start=std::chrono::steady_clock::now();
  for (int run=0;run<100;++run)
    contiguous_batches(keys.size(),[&](std::size_t i){return keys[i];},
      [&](std::size_t,std::size_t count){++batches;commands+=count;});
  const auto us=std::chrono::duration_cast<std::chrono::microseconds>(
    std::chrono::steady_clock::now()-start).count();
  if (commands!=10000000 || batches!=200000) return 3;
  std::printf("CPU batch planner: %zu commands, %zu batches, %lld us\n",
    commands,batches,static_cast<long long>(us));
}
