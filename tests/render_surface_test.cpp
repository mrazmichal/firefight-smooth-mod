#include "1sp_render.h"
#include <cstdlib>
using namespace ff_render;
static void require(bool b) { if(!b) std::abort(); }
template<class F> static void rejects(F f) {
  bool caught=false; try { f(); } catch(const std::logic_error&) { caught=true; }
  require(caught);
}
int main() {
  auto root=std::make_shared<SurfaceStorage>(8,6,12);
  SurfaceView a(root);
  auto b=a.subview({1,1,6,4}).subview({2,1,3,2});
  require(b.rect.x==3 && b.rect.y==2 && b.aliases(a));
  Queue q; CpuBackend cpu;
  Command clear(Operation::clear,a); clear.color=2; q.submit(clear); clear.color=9;
  Command fill(Operation::rectangle,b); fill.area={0,0,3,2}; fill.color=7; q.submit(fill);
  Command copy(Operation::copy,a); copy.source=b; copy.sourceArea={0,0,3,2}; copy.area={4,2,3,2}; q.submit(copy);
  q.flush(cpu);
  require(root->cpuRead()[2*12+3]==7 && root->cpuRead()[2*12+6]==7);
  require(root->cpuRead()[2*12+2]==2 && root->cpuRead()[2*12+8]==0);
  auto old=b; a=SurfaceView(std::make_shared<SurfaceStorage>(4,4,4)); root.reset();
  require(!old.aliases(a) && old.storage->cpuRead()[2*12+3]==7);
  auto sync=std::make_shared<SurfaceStorage>(4,4,4,Role::synchronized);
  SurfaceView v(sync); sync->uploaded(); sync->gpuWritten();
  rejects([&]{sync->cpuRead();}); rejects([&]{sync->cpuWrite();});
  sync->readback(std::vector<uint8_t>(16,5)); require(sync->cpuRead()[0]==5);
  sync->invalidateGpu(); rejects([&]{v.validate();});
  require(sync->cpuRead()[0]==5);
  auto visual=std::make_shared<SurfaceStorage>(4,4,4,Role::visual);
  visual->gpuWritten(); rejects([&]{visual->cpuRead();});
  visual->invalidateGpu(); require(visual->authority()==Authority::invalid);
}
