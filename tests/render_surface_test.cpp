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
  Command effect(Operation::effect,b);
  effect.area={0,0,3,2}; effect.lut.resize(256);
  for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+1);
  q.submit(effect); effect.lut[7]=99; q.flush(cpu);
  require(root->cpuRead()[2*12+3]==8);
  // Legacy keyed copies observe preceding writes in the same row.
  auto line=std::make_shared<SurfaceStorage>(5,1,5);
  SurfaceView lv(line);
  for(int i=0;i<5;++i) lv.cpuWrite()[i]=uint8_t(i+1);
  Command overlap(Operation::copy,lv);
  overlap.sourceArea={0,0,4,1}; overlap.area={1,0,4,1};
  overlap.copyOrder=CopyOrder::legacyRows; overlap.keyedCopy=true;
  cpu.execute(overlap);
  for(int i=0;i<5;++i) require(lv.cpuRead()[i]==1);
  auto old=b; a=SurfaceView(std::make_shared<SurfaceStorage>(4,4,4)); root.reset();
  require(!old.aliases(a) && old.storage->cpuRead()[2*12+3]==8);
  uint8_t external[32]={};
  auto ext=std::make_shared<SurfaceStorage>(external,6,4,8);
  SurfaceView extRoot(ext);
  auto extChild=extRoot.subview({2,1,3,2});
  extChild.cpuWrite()[0]=12;
  require(external[10]==12);
  Command pending(Operation::clear,extChild); q.submit(pending);
  ext->invalidateExternal();
  rejects([&]{q.flush(cpu);}); require(q.empty());
  rejects([&]{extChild.cpuRead();});
  rejects([&]{extRoot.cpuWrite();});
  auto sync=std::make_shared<SurfaceStorage>(4,4,4,Role::synchronized);
  SurfaceView v(sync); sync->uploaded(); sync->gpuWritten();
  rejects([&]{sync->cpuRead();}); rejects([&]{sync->cpuWrite();});
  sync->readback(std::vector<uint8_t>(16,5)); require(sync->cpuRead()[0]==5);
  sync->invalidateGpu(); rejects([&]{v.validate();});
  require(sync->cpuRead()[0]==5);
  auto visual=std::make_shared<SurfaceStorage>(4,4,4,Role::visual);
  visual->gpuWritten(); rejects([&]{visual->cpuRead();});
  struct RecordingBackend final: Backend {
    int calls=0;
    bool fail=false;
    void execute(const Command&) override {
      ++calls;
      if(fail) throw std::logic_error("strict failure");
    }
  } recorder;
  require(!ScopedRenderTarget::active());
  {
    SurfaceView vr(visual);
    ScopedRenderTarget binding(vr,recorder);
    require(ScopedRenderTarget::active());
    require(!ScopedRenderTarget::owns(a));
    Command draw(Operation::clear,vr.subview({1,1,2,2}));
    ScopedRenderTarget::execute(draw,cpu); require(recorder.calls==1);
    Command cpuDraw(Operation::clear,a); cpuDraw.color=42;
    ScopedRenderTarget::execute(cpuDraw,cpu);
    require(a.cpuRead()[0]==42 && recorder.calls==1);
    rejects([&]{ScopedRenderTarget nested(vr,recorder);});
    Command readGpu(Operation::copy,a); readGpu.source=vr;
    rejects([&]{ScopedRenderTarget::execute(readGpu,cpu);});
    recorder.fail=true;
    rejects([&]{ScopedRenderTarget::execute(draw,cpu);});
    require(recorder.calls==2);
  }
  require(!ScopedRenderTarget::active());
  // A bound synchronized root may acquire CPU authority during an explicit
  // handoff. Legacy Screen borrows must still reject it until unbound.
  auto handoff=std::make_shared<SurfaceStorage>(4,4,4,Role::synchronized);
  handoff->gpuWritten();
  SurfaceView hv(handoff);
  auto child=hv.subview({1,1,2,2});
  {
    ScopedRenderTarget binding(hv,recorder);
    rejects([&]{ScopedRenderTarget::legacyRead(child);});
    rejects([&]{ScopedRenderTarget::legacyWrite(child);});
    handoff->readback(std::vector<uint8_t>(16,9));
    rejects([&]{ScopedRenderTarget::legacyRead(hv);});
    rejects([&]{ScopedRenderTarget::legacyWrite(child);});
    ScopedRenderTarget::legacyWrite(a)[0]=17;
    require(ScopedRenderTarget::legacyRead(a)[0]==17);
    require(handoff->authority()==Authority::both);
  }
  require(ScopedRenderTarget::legacyRead(child)[0]==9);
  ScopedRenderTarget::legacyWrite(child)[0]=11;
  require(handoff->authority()==Authority::cpu);
  // A physical native target is also protected, not just its logical token.
  auto physical=std::make_shared<SurfaceStorage>(4,4,4,Role::synchronized);
  physical->gpuWritten();
  SurfaceView pv(physical);
  {
    ScopedRenderTarget binding(SurfaceView(visual),pv,recorder);
    physical->readback(std::vector<uint8_t>(16,3));
    rejects([&]{ScopedRenderTarget::legacyRead(pv);});
    rejects([&]{ScopedRenderTarget::legacyWrite(pv.subview({0,0,1,1}));});
    require(physical->authority()==Authority::both);
  }
  require(ScopedRenderTarget::legacyRead(pv)[0]==3);
  rejects([&]{ScopedRenderTarget::execute(Command(Operation::clear,SurfaceView(visual)),cpu);});
  visual->invalidateGpu(); require(visual->authority()==Authority::invalid);
}
