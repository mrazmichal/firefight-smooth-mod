#include "1sp_render.h"
#include "1sp_native_cpu.h"
#include <cstdlib>
using namespace ff_render;
static void require(bool b) { if(!b) std::abort(); }
template<class F> static void rejects(F f) {
  bool caught=false; try { f(); } catch(const std::logic_error&) { caught=true; }
  require(caught);
}
int main() {
  // G02: queue snapshots CPU geometry without changing GPU geometry metadata.
  {
    SurfaceView v(std::make_shared<SurfaceStorage>(4,4,4));
    struct Probe final: Backend {
      int count=0;
      void execute(const Command& c) override {
        require(c.coordinates==Coordinates::fractional16);
        require(c.x16==-12345 && c.y16==67890 && c.nativeW==2.5 && c.nativeH==3.25);
        require(c.area.w==3 && c.area.h==4 && c.sequence==uint64_t(count+1));
        require(c.cpuFractionalGeometry==(count==1));
        require(c.cpuX16==(count==1?-32768:0));
        require(c.cpuY16==(count==1?16384:0));
        require(c.w16==(count==1?131072:0) && c.h16==(count==1?65536:0));
        ++count;
      }
    } probe;
    Command c(Operation::sprite,v);
    c.coordinates=Coordinates::fractional16;
    c.x16=-12345; c.y16=67890; c.nativeW=2.5; c.nativeH=3.25;
    c.area={0,0,3,4};
    Queue q; q.submit(c);
    c.cpuFractionalGeometry=true; c.cpuX16=-32768; c.cpuY16=16384;
    c.w16=131072; c.h16=65536; q.submit(c);
    c.x16=0; c.cpuX16=0; q.flush(probe);
    require(probe.count==2 && q.empty());
  }
  // G08/G10: failed resize retains completed frame; packed captures use native pixels.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(3,2,5));
    std::memset(picture.cpuWrite(),88,10);
    NativeCpuSession session;
    require(session.beginFrame(picture,5,3,4));
    CpuBackend cpu;
    Command r(Operation::rectangle,picture);
    r.area={1,0,1,2}; r.color=12;
    ScopedRenderTarget::execute(r,cpu);
    auto physical=ScopedRenderTarget::cpuPresentation(picture);
    auto child=picture.subview({1,0,1,2});
    require(ScopedRenderTarget::capture(child)==std::vector<uint8_t>({12,12}));
    require(ScopedRenderTarget::capturePhysical(child)==std::vector<uint8_t>({12,12,12}));
    require(ScopedRenderTarget::sample(child,0,1)==12);
    rejects([&]{ScopedRenderTarget::sample(child,1,0);});
    session.endFrame(true);
    rejects([&]{session.prepare(picture,32767,32767);});
    require(session.restoreLegacy(picture));
    require(picture.cpuRead()[1]==12 && picture.cpuRead()[6]==12);
    require(picture.cpuRead()[3]==88 && picture.cpuRead()[4]==88 &&
            picture.cpuRead()[8]==88 && picture.cpuRead()[9]==88);
    require(session.beginFrame(picture,5,3,4));
    session.endFrame(true);
    rejects([&]{session.beginFrame(picture,32767,32767);});
    require(!session.restoreLegacy(picture));
    require(!ScopedRenderTarget::active());
    require(session.beginFrame(picture,5,3,7));
    require(ScopedRenderTarget::cpuPresentation(picture).aliases(physical));
    require(ScopedRenderTarget::capturePhysical(picture)==std::vector<uint8_t>(15,7));
    session.reset();
    require(!ScopedRenderTarget::active());
  }
  // A fresh view of invalidated external storage cannot revive a bound frame.
  {
    uint8_t bytes[8]={};
    auto storage=std::make_shared<SurfaceStorage>(bytes,4,2,4);
    SurfaceView picture(storage);
    NativeCpuSession session;
    require(session.beginFrame(picture,8,4,3));
    storage->invalidateExternal();
    SurfaceView fresh(storage);
    rejects([&]{ScopedRenderTarget::physicalCaptureBounds(fresh);});
    rejects([&]{ScopedRenderTarget::capturePhysical(fresh);});
    session.endFrame(false);
  }
  // G15: adjacent fractional terrain tiles, weather LUT and particle
  // compose in submission order on a noninteger physical target.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuSession session;
    require(session.beginFrame(picture,7,5,3));
    CpuBackend cpu;
    Command tile(Operation::rectangle,picture);
    tile.coordinates=Coordinates::fractional16; tile.cpuFractionalGeometry=true;
    tile.cpuX16=-32768; tile.cpuY16=0; tile.w16=2*65536; tile.h16=2*65536;
    tile.color=10;
    ScopedRenderTarget::execute(tile,cpu);
    tile.cpuX16+=tile.w16; tile.color=20;
    ScopedRenderTarget::execute(tile,cpu);
    Command fog=tile; fog.op=Operation::effect;
    fog.cpuX16=65536; fog.cpuY16=0; fog.w16=2*65536;
    fog.lut.resize(256);
    for(int i=0;i<256;++i) fog.lut[i]=uint8_t(i+1);
    ScopedRenderTarget::execute(fog,cpu);
    Command rain=tile;
    rain.cpuX16=2*65536; rain.cpuY16=32768;
    rain.w16=rain.h16=65536; rain.color=42;
    ScopedRenderTarget::execute(rain,cpu);
    auto pixels=ScopedRenderTarget::capturePhysical(picture);
    require(pixels.size()==35);
    for(int y=0;y<5;++y) for(int x=0;x<7;++x) {
      // Logical pixel centers are lx/14 and ly/10.
      const int lx=4*(2*x+1), ly=2*(2*y+1);
      int expected=lx<21?10:lx<49?20:3;
      if(lx>=14 && lx<42) ++expected;
      if(lx>=28 && lx<42 && ly>=5 && ly<15) expected=42;
      require(pixels[y*7+x]==expected);
    }
    session.endFrame(false);
    require(!session.restoreLegacy(picture));
  }
  // G16: the same stock rectangle projects differently in world and HUD
  // passes, with a centered expanded world and no projection leakage.
  for(int percent: {100,125,150}) {
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,8,10));
    NativeCpuSession session;
    require(session.beginFrame(picture,24,24,3));
    CpuBackend cpu;
    const bool world=session.beginWorld(picture,percent);
    require(world==(percent>100));
    Command r(Operation::rectangle,picture);
    r.area={0,0,8,8}; r.color=10;
    ScopedRenderTarget::execute(r,cpu);
    if(world) {
      rejects([&]{session.beginWorld(picture,percent);});
      rejects([&]{ScopedRenderTarget::capturePhysical(picture);});
    }
    session.endWorld();
    r.area={0,0,2,2}; r.color=42;
    ScopedRenderTarget::execute(r,cpu);
    const auto pixels=ScopedRenderTarget::capturePhysical(picture);
    require(pixels.size()==576);
    const int extent=8*percent/100;
    for(int y=0;y<24;++y) for(int x=0;x<24;++x) {
      const int lx=(2*x+1)*extent-24*(extent-8);
      const int ly=(2*y+1)*extent-24*(extent-8);
      const bool stock=lx>=0 && lx<384 && ly>=0 && ly<384;
      require(pixels[y*24+x]==(x<6&&y<6?42:stock?10:3));
    }
    session.endFrame(false);
    require(!session.restoreLegacy(picture));
  }
  // The upper HUD keeps the stock gap-to-height ratio during zoom.
  for(int percent: {100,125,150}) {
    SurfaceView picture(std::make_shared<SurfaceStorage>(640,400,640));
    NativeCpuSession session;
    require(session.beginFrame(picture,960,600));
    CpuBackend cpu;
    require(session.beginWorld(picture,percent,NativeProjectionScope::hudTop)==(percent>100));
    require(!ScopedRenderTarget::expandedWorld(picture));
    Command panel(Operation::rectangle,picture);
    panel.area={248,8,144,16}; panel.color=42;
    ScopedRenderTarget::execute(panel,cpu);
    Command message(Operation::glyph,picture);
    message.area={316,30,8,8}; message.scale=1; message.color=43;
    message.coverage.assign(64,1);
    ScopedRenderTarget::execute(message,cpu);
    session.endWorld();
    const auto pixels=ScopedRenderTarget::capturePhysical(picture);
    int top=600,height=0;
    for(int y=0;y<600;++y) if(pixels[y*960+480]==42) {
      top=std::min(top,y);
      ++height;
    }
    require(height>0 && std::abs(2*top-height)<=1);
    const int messageTop=4500/percent;
    require(pixels[messageTop*960+480]==43 && pixels[(messageTop-1)*960+480]==0);
    require(session.beginWorld(picture,percent,NativeProjectionScope::hudBottomLeft)==(percent>100));
    Command dialogue(Operation::rectangle,picture);
    dialogue.area={8,320,64,16}; dialogue.color=44;
    ScopedRenderTarget::execute(dialogue,cpu);
    session.endWorld();
    const auto withDialogue=ScopedRenderTarget::capturePhysical(picture);
    const int left=(1200+percent/2-1)/percent;
    const int topFromBottom=(12000+percent/2)/percent;
    const int start=(600-topFromBottom)*960+left;
    require(withDialogue[start]==44 && withDialogue[start-1]==0 && withDialogue[start-960]==0);
    session.endFrame(false);
  }
  // Fractional primitive composition in a clipped, padded nested view.
  {
    auto storage=std::make_shared<SurfaceStorage>(8,5,11);
    SurfaceView full(storage);
    auto v=full.subview({1,1,6,3});
    std::memset(storage->cpuWrite(),99,55);
    CpuBackend cpu;
    Queue q;
    Command rect(Operation::rectangle,v);
    rect.coordinates=Coordinates::fractional16; rect.cpuFractionalGeometry=true;
    rect.cpuX16=-32768; rect.cpuY16=32768; rect.w16=4*65536; rect.h16=2*65536;
    rect.color=7; rect.clip={1,0,4,3};
    q.submit(rect);
    Command effect=rect; effect.op=Operation::effect;
    effect.cpuX16=2*65536+32768; effect.w16=65536;
    effect.lut.resize(256);
    for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+1);
    q.submit(effect);
    Command glyph(Operation::glyph,v);
    glyph.coordinates=Coordinates::fractional16; glyph.cpuFractionalGeometry=true;
    glyph.cpuX16=32768; glyph.cpuY16=32768; glyph.w16=3*65536; glyph.h16=2*65536;
    glyph.texelWidth=2; glyph.rows=2; glyph.coverage={1,0,0,1}; glyph.color=0;
    glyph.mirror=2;
    q.submit(glyph); q.flush(cpu);
    const int expected[3][6]={{99,7,0,99,99,99},{0,0,8,99,99,99},{99,99,99,99,99,99}};
    // Pixel centers at x=.5,1.5,2.5 sample the 2-column glyph as 0,0,1.
    for(int y=0;y<5;++y) for(int x=0;x<11;++x)
      require(storage->cpuRead()[y*11+x]==
        (y>=1&&y<4&&x>=1&&x<7?expected[y-1][x-1]:99));
    auto before=ScopedRenderTarget::capture(full);
    glyph.coverage.pop_back();
    rejects([&]{cpu.execute(glyph);});
    require(ScopedRenderTarget::capture(full)==before);
    rect.w16=-1;
    rejects([&]{cpu.execute(rect);});
    require(ScopedRenderTarget::capture(full)==before);
  }
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,7));
    NativeCpuSession session;
    require(session.beginFrame(picture,8,4,3));
    CpuBackend cpu;
    Command rect(Operation::rectangle,picture.subview({1,0,2,1}));
    rect.area={0,0,2,1}; rect.color=9;
    ScopedRenderTarget::execute(rect,cpu);
    require(ScopedRenderTarget::capture(picture)==std::vector<uint8_t>({3,9,9,3,3,3,3,3}));
    require(ScopedRenderTarget::sample(picture,1,0)==9);
    const auto bounds=ScopedRenderTarget::physicalCaptureBounds(picture);
    require(bounds.w==8 && bounds.h==4);
    require(ScopedRenderTarget::capturePhysical(picture).size()==32);
    auto physical=ScopedRenderTarget::cpuPresentation(picture);
    require(!physical.aliases(picture));
    rejects([&]{ScopedRenderTarget::legacyRead(physical);});
    rejects([&]{ScopedRenderTarget::capture(physical);});
    rejects([&]{ScopedRenderTarget::capturePhysical(physical);});
    rejects([&]{ScopedRenderTarget::legacyWrite(picture);});
    SurfaceView work(std::make_shared<SurfaceStorage>(2,2,2));
    Command workRect(Operation::rectangle,work);
    workRect.area={0,0,2,2}; workRect.color=11;
    ScopedRenderTarget::execute(workRect,cpu);
    require(ScopedRenderTarget::sample(work,0,0)==11);
    rejects([&]{ScopedRenderTarget::legacyRead(picture);});
    session.endFrame(true);
    require(session.restoreLegacy(picture));
    require(picture.cpuRead()[1]==9 && picture.cpuRead()[4]==0);
    require(!session.restoreLegacy(picture));
    require(!session.prepare(picture,8,4));
    require(session.beginFrame(picture,8,4,5));
    require(ScopedRenderTarget::cpuPresentation(picture).aliases(physical));
    rejects([&]{session.beginFrame(picture,8,4);});
    rejects([&]{session.restoreLegacy(picture);});
    rejects([&]{ScopedRenderTarget::legacyWrite(physical.subview({0,0,1,1}));});
    session.endFrame(false);
    require(!session.restoreLegacy(picture));
    require(session.beginFrame(picture,8,4,6));
    session.endFrame(true);
    require(!session.beginFrame(picture,0,4));
    require(!session.restoreLegacy(picture));
    require(session.prepare(picture,12,6));
    require(session.beginFrame(picture,12,6,7));
    require(!ScopedRenderTarget::cpuPresentation(picture).aliases(physical));
    session.reset();
    require(!ScopedRenderTarget::active());
    require(!session.restoreLegacy(picture));
  }
  {
    SurfaceView v(std::make_shared<SurfaceStorage>(6,1,8));
    for(int i=0;i<6;++i) v.cpuWrite()[i]=uint8_t(i+1);
    Command c(Operation::copy,v);
    c.coordinates=Coordinates::fractional16; c.cpuFractionalGeometry=true;
    c.cpuX16=65536; c.w16=4*65536; c.h16=65536; c.sourceArea={0,0,4,1};
    CpuBackend cpu; cpu.execute(c);
    require(v.cpuRead()[1]==1 && v.cpuRead()[4]==4);
    c.op=Operation::sampledEffect; c.sourceArea={1,0,1,1}; c.lut.resize(256,7);
    cpu.execute(c); require(v.cpuRead()[1]==7 && v.cpuRead()[4]==7);
  }
  // G07: nested view and explicit clip at noninteger physical scale.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,4,6));
    NativeCpuTarget target(picture,7,5);
    require(target.view().rect.w==7 && target.view().rect.h==5);
    require(!target.view().aliases(picture));
    std::memset(target.view().cpuWrite(),3,35);
    auto nested=picture.subview({1,1,3,3}).subview({1,0,2,2});
    Command rect(Operation::rectangle,nested);
    rect.area={0,0,2,2}; rect.clip={0,0,1,2}; rect.color=17;
    target.execute(rect);
    // Independent pixel-center oracle: logical [2,3) x [1,3).
    for(int y=0;y<5;++y) for(int x=0;x<7;++x) {
      const bool covered=(2*x+1)*4>=2*2*7 && (2*x+1)*4<2*3*7 &&
                         (2*y+1)*4>=2*1*5 && (2*y+1)*4<2*3*5;
      require(target.view().cpuRead()[y*7+x]==(covered?17:3));
    }
    auto before=target.capturePhysicalView(picture);
    SurfaceView foreign(std::make_shared<SurfaceStorage>(4,4,6));
    Command bad(Operation::rectangle,foreign);
    bad.area={0,0,4,4}; bad.color=42;
    rejects([&]{target.execute(bad);});
    rejects([&]{target.capturePhysicalView(foreign);});
    rejects([&]{target.cpuPresentationView(nested);});
    rect.clip={0,0,3,2};
    rejects([&]{target.execute(rect);});
    require(target.capturePhysicalView(picture)==before);
    for(int i=0;i<24;++i) require(picture.storage->cpuRead()[i]==0);
  }
  // G05: independent source identity, scaled nearest sampling, snapshot and LUT order.
  {
    SurfaceView src(std::make_shared<SurfaceStorage>(5,2,7));
    SurfaceView dst(std::make_shared<SurfaceStorage>(8,2,10));
    std::memset(src.cpuWrite(),91,14);
    std::memset(dst.cpuWrite(),99,20);
    auto s=src.subview({1,1,3,1});
    s.cpuWrite()[0]=10; s.cpuWrite()[1]=20; s.cpuWrite()[2]=30;
    auto d=dst.subview({1,0,6,1});
    Command c(Operation::copy,d);
    c.source=s; c.sourceArea={0,0,3,1};
    c.coordinates=Coordinates::fractional16; c.cpuFractionalGeometry=true;
    c.cpuX16=32768; c.w16=5*65536; c.h16=65536;
    CpuBackend cpu; cpu.execute(c);
    const int expected[]={10,10,20,20,30,99};
    for(int x=0;x<6;++x) require(d.cpuRead()[x]==expected[x]);
    require(dst.cpuRead()[0]==99 && dst.cpuRead()[7]==99 && dst.cpuRead()[8]==99);
    require(s.cpuRead()[0]==10 && s.cpuRead()[1]==20 && s.cpuRead()[2]==30);
    c.source=d; c.sourceArea={0,0,3,1};
    c.cpuX16=65536; c.w16=5*65536;
    cpu.execute(c);
    const int overlap[]={10,10,10,10,20,20};
    for(int x=0;x<6;++x) require(d.cpuRead()[x]==overlap[x]);
    Command effect=c; effect.op=Operation::sampledEffect;
    effect.sourceArea={4,0,1,1}; effect.lut.resize(256);
    for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+3);
    Queue q; q.submit(effect); q.submit(effect); q.flush(cpu);
    for(int x=1;x<6;++x) require(d.cpuRead()[x]==26);
    require(d.cpuRead()[0]==10);
    auto before=ScopedRenderTarget::capture(dst);
    effect.source=s; effect.sourceArea={0,0,1,1};
    rejects([&]{cpu.execute(effect);});
    require(ScopedRenderTarget::capture(dst)==before);
  }
  // Fractional sprite: two rows, [covered 0, transparent, covered 7],
  // [covered 9, covered 9, transparent]. Distinct coverage and index zero.
  {
    auto storage=std::make_shared<SurfaceStorage>(10,8,13);
    SurfaceView full(storage);
    auto v=full.subview({1,1,8,6});
    CpuBackend backend;
    Command sprite(Operation::sprite,v);
    sprite.coordinates=Coordinates::fractional16; sprite.cpuFractionalGeometry=true;
    sprite.texelWidth=3; sprite.rows=2;
    sprite.definition={12,0,2,0,0,0,255,255,0,1,0,255,255,7,
                       7,0,1,0,0,0,254,255,9,255,255};
    // Each texel spans 2.5 by 1.5 drawable pixels.
    sprite.cpuX16=-32768; sprite.cpuY16=16384;
    sprite.w16=491520; sprite.h16=196608;
    sprite.clip={1,0,6,5};
    for(int mode : {0,1,2,3,5,6}) for(int flip : {0,2}) {
      std::memset(storage->cpuWrite(),23,8*13);
      sprite.mode=mode; sprite.mirror=flip; sprite.color=0;
      sprite.lut.resize(mode==2||mode==3?256:mode==5||mode==6?65536:0);
      for(size_t i=0;i<sprite.lut.size();++i)
        sprite.lut[i]=uint8_t((i/256*11+i%256*3+17)%256);
      backend.execute(sprite);
      const int source[2][3]={{0,-1,7},{9,9,-1}};
      for(int y=0;y<8;++y) for(int x=0;x<13;++x) {
        const int vx=x-1,vy=y-1;
        int expected=23;
        const double sx=(vx+0.5+0.5)/2.5,sy=(vy+0.5-0.25)/1.5;
        if(vx>=1&&vx<7&&vy>=0&&vy<5&&sx>=0&&sx<3&&sy>=0&&sy<2) {
          const int ink=source[flip?1-int(sy):int(sy)][int(sx)];
          if(ink>=0) {
            switch(mode) {
              case 0: expected=ink; break;
              case 1: expected=0; break;
              case 2: expected=sprite.lut[ink]; break;
              case 3: expected=sprite.lut[23]; break;
              case 5: expected=sprite.lut[ink*256+23]; break;
              case 6: expected=sprite.lut[23*256+ink]; break;
            }
          }
        }
        require(storage->cpuRead()[y*13+x]==expected);
      }
    }
    // Half-open edges shared by adjacent tiles; no gaps or double effects.
    std::memset(storage->cpuWrite(),0,8*13);
    Command tile(Operation::sprite,v);
    tile.coordinates=Coordinates::fractional16; tile.cpuFractionalGeometry=true;
    tile.texelWidth=tile.rows=1; tile.definition={7,0,1,0,0,0,255,255,0,255,255};
    tile.mode=3; tile.lut.resize(256);
    for(int i=0;i<256;++i) tile.lut[i]=uint8_t(i+1);
    tile.cpuX16=32768; tile.cpuY16=0; tile.w16=163840; tile.h16=65536;
    Queue tiles; tiles.submit(tile); tile.cpuX16+=tile.w16; tiles.submit(tile);
    tiles.flush(backend);
    for(int x=0;x<8;++x) require(v.cpuRead()[x]==(x<5?1:0));
    auto before=ScopedRenderTarget::capture(full);
    tile.definition.pop_back();
    rejects([&]{backend.execute(tile);});
    require(ScopedRenderTarget::capture(full)==before);
    tile.mode=4;
    rejects([&]{backend.execute(tile);});
  }
  // Ordered shadow reads see previous writes, not a snapshot.
  {
    SurfaceView v(std::make_shared<SurfaceStorage>(6,2,8));
    for(int i=0;i<6;++i) v.cpuWrite()[i]=uint8_t(i+1);
    Command shadow(Operation::sprite,v);
    shadow.coordinates=Coordinates::fractional16; shadow.cpuFractionalGeometry=true;
    shadow.mode=4; shadow.texelWidth=2; shadow.rows=1;
    shadow.definition={7,0,1,0,0,0,254,255,0,255,255};
    shadow.cpuX16=65536; shadow.w16=4*65536; shadow.h16=65536;
    shadow.shadowOffset=-1;
    CpuBackend cpu; cpu.execute(shadow);
    for(int i=0;i<5;++i) require(v.cpuRead()[i]==1);
    require(v.cpuRead()[5]==6);
    auto before=ScopedRenderTarget::capture(v);
    shadow.shadowOffset=-2;
    rejects([&]{cpu.execute(shadow);});
    require(ScopedRenderTarget::capture(v)==before);
    // Literal blocks visit both rows before moving to the next texel.
    // A source offset of -stride+1 makes this differ from a fill run.
    SurfaceView a(std::make_shared<SurfaceStorage>(6,3,8));
    for(int y=0;y<3;++y) for(int x=0;x<6;++x)
      a.cpuWrite()[y*8+x]=uint8_t(10*y+x);
    shadow.destination=a; shadow.source=a;
    shadow.cpuX16=0; shadow.cpuY16=65536; shadow.w16=4*65536; shadow.h16=2*65536;
    shadow.clip={0,0,6,3}; shadow.shadowOffset=-7;
    shadow.definition={8,0,1,0,0,0,2,0,7,8,255,255};
    cpu.execute(shadow);
    require(a.cpuRead()[16]==2 && a.cpuRead()[17]==12);
    require(a.cpuRead()[18]==4 && a.cpuRead()[19]==14);
  }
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
