#include "../source/engine/1sp/1sp_gpu_atlas.h"
#include "../source/engine/1sp/1sp_gpu_batch.h"
#include <chrono>
#include <cstdio>
#include <vector>
using namespace ff_gpu;
int main() {
  AtlasAllocator a(64,32,2048);
  AtlasAllocator::Handle h,j,k;
  if (a.side()!=32 || !a.allocate(16,32,h) || !a.pin(h) ||
      !a.allocate(16,32,j) || a.allocate(1,1,k) ||
      !a.release(h) || !a.allocate(32,32,k) || a.valid(h) ||
      !a.valid(k) || a.bytes()!=2048 || a.allocate(33,1,j)) return 1;
  std::vector<BatchKey> keys={{1,false},{1,false},{1,true},{1,false},{2,false}};
  std::vector<std::size_t> sizes;
  contiguous_batches(keys.size(),[&](std::size_t i){return keys[i];},
    [&](std::size_t begin,std::size_t count){
      if (begin+count<=keys.size()) sizes.push_back(count);
    });
  if (sizes!=std::vector<std::size_t>{2,1,1,1}) return 2;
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
