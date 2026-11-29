#include "1sp_render.h"
#include "1sp_native_cpu.h"
#include "1sp_visual_phase.h"
#include <cstdlib>
using namespace ff_render;
static void require(bool b) { if(!b) std::abort(); }
template<class F> static void rejects(F f) {
  bool caught=false; try { f(); } catch(const std::logic_error&) { caught=true; }
  require(caught);
}
int main() {
  // Ship panel projection matches world scale, not an extra half-size pass.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(12,8,12));
    NativeCpuTarget native(picture,18,12);
    ScopedRenderTarget binding(picture,native,ScopedRenderTarget::Kind::nativeCpu);
    Command clear(Operation::clear,picture); clear.color=3; native.execute(clear);
    {
      NativeCpuTarget::WorldPass hud(native,150);
      Command panel(Operation::rectangle,picture);
      panel.area={2,0,8,2}; panel.color=9; native.execute(panel);
      rejects([&]{ScopedRenderTarget::HalfHudScope nested(picture);});
    }
    const auto* px=native.view().cpuRead();
    require(px[2*18+5]==9&&px[3*18+12]==9);
    require(px[2*18+4]==3&&px[2*18+13]==3&&px[1*18+5]==3);
    Command overlay(Operation::rectangle,picture);
    overlay.area={0,0,2,2}; overlay.color=7; native.execute(overlay);
    require(px[0]==7&&px[2*18+2]==7);
  }

  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(12,8,12));
    NativeCpuTarget native(picture,24,16);
    ScopedRenderTarget binding(picture,native,ScopedRenderTarget::Kind::nativeCpu);
    Command clear(Operation::clear,picture); clear.color=3; native.execute(clear);
    {
      ScopedRenderTarget::HalfHudScope hud(picture);
      rejects([&]{ScopedRenderTarget::HalfHudScope nested(picture);});
      rejects([&]{NativeCpuTarget::WorldPass zoom(native,150);});
      Command r(Operation::rectangle,picture); r.area={2,0,8,2}; r.color=9; native.execute(r);
      r.area={2,6,8,2}; r.color=7; native.execute(r);
      Command effect(Operation::effect,picture); effect.area={2,0,2,2};
      for(int i=0;i<256;++i) effect.lut.push_back(uint8_t(i+1));
      native.execute(effect);
    }
    const auto* px=native.view().cpuRead();
    require(px[8]==10&&px[10]==9&&px[7]==3&&px[16]==3);
    require(px[2*24+8]==3&&px[14*24+8]==7&&px[15*24+15]==7);
    Command r(Operation::rectangle,picture); r.area={0,0,1,1}; r.color=5; native.execute(r);
    require(px[0]==5);
  }

  {
    const auto l=half_hud_layout(12,8,8,8);
    require(l.valid()&&l.left==4&&l.destX(7)==7);
    require(l.destY(0)==0&&l.destY(3)==1&&l.destY(4)==6&&l.destY(7)==7);
    uint8_t dst[8*14],scratch[8*8];
    for(int i=0;i<8*14;++i) dst[i]=uint8_t(i);
    uint8_t before[8*14]; std::memcpy(before,dst,sizeof(dst));
    require(half_hud_compose(dst,14,12,8,8,8,scratch,[]{}));
    require(std::memcmp(dst,before,sizeof(dst))==0);
    require(half_hud_compose(dst,14,12,8,8,8,scratch,[&]{
      for(int y=0;y<2;++y) for(int x=0;x<2;++x) scratch[y*8+x]+=10;
      scratch[7*8+7]=0;
    }));
    require(dst[4]==uint8_t(before[4]+10));
    require(dst[7*14+7]==0);
    require(dst[2*14+4]==before[2*14+4]&&dst[13]==before[13]);
  }

  require(input_zoom_percent(true,true,150)==150);
  require(input_zoom_percent(true,false,150)==100);
  require(input_zoom_percent(false,true,150)==100);
  require(input_zoom_percent(true,true,999)==150);
  require(input_zoom_percent(true,true,0)==100);
  {
    const Viewport dst{100,50,960,600,0};
    const auto stock=stock_input_viewport(dst,320,200,320,200,100,1200,800,600,400);
    require(stock.x==50&&stock.y==25&&stock.w==480&&stock.h==300);
    const auto zoom=stock_input_viewport(dst,320,200,320,200,150,1200,800,600,400);
    require(zoom.x==130&&zoom.y==75&&zoom.w==320&&zoom.h==200);
    const auto wide=stock_input_viewport({0,0,1440,600,0},480,200,320,200,150,1440,600,1440,600);
    require(wide.x==400&&wide.y==100&&wide.w==640&&wide.h==400);
    require(!stock_input_viewport(dst,320,200,320,200,150,0,800,600,400).valid());
    // At 150%, a 603-pixel drawable has a left edge of 100.5.
    // Scaling to an 800-point window must retain that half pixel.
    const auto fractional=stock_input_viewport({0,0,603,303,0},
        320,200,320,200,150,603,303,800,400);
    require(fractional.x==133 && fractional.y==66 &&
            fractional.w==533 && fractional.h==267);
    const auto odd=stock_input_viewport({3,7,601,301,0},
        320,200,320,200,150,611,317,777,401);
    require(odd.x==131 && odd.y==72 && odd.w==509 && odd.h==254);
    require(!stock_input_viewport({-1,0,603,303,0},
        320,200,320,200,150,603,303,800,400).valid());
    require(!stock_input_viewport({1,0,603,303,0},
        320,200,320,200,150,603,303,800,400).valid());
  }

  {
    std::vector<double> copies;
    weather_repeats(10.5,320,-80,400,[&](double v){copies.push_back(v);});
    require(copies.size()==2&&copies[0]==10.5&&copies[1]==330.5);
    copies.clear();
    weather_repeats(310,320,-80,400,[&](double v){copies.push_back(v);});
    require(copies.size()==2&&copies[0]==-10&&copies[1]==310);
    copies.clear();
    weather_repeats(0,200,0,200,[&](double v){copies.push_back(v);});
    require(copies.size()==1&&copies[0]==0);
    weather_repeats(0,0,0,200,[&](double){require(false);});
  }

  // Reflected night masks operate on destination indices, including corners.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,8,8));
    SurfaceView mask(std::make_shared<SurfaceStorage>(8,8,8));
    NativeCpuTarget native(picture,12,12);
    ScopedRenderTarget binding(picture,native,ScopedRenderTarget::Kind::nativeCpu);
    NativeCpuTarget::WorldPass zoom(native,150);
    Command clear(Operation::clear,picture); clear.color=10; native.execute(clear);
    mask.cpuWrite()[0]=1;
    uint8_t lut[256]; for(int i=0;i<256;++i) lut[i]=uint8_t(i+1);
    ScopedRenderTarget::reflectedNightMask(picture,mask,1,lut,false);
    const auto* pixels=native.view().cpuRead();
    require(pixels[2*12+2]==11);
    require(pixels[1*12+1]==11);
    require(pixels[0]==10);
    require(pixels[6*12+6]==10);
    for(int i=0;i<64;++i) require(picture.cpuRead()[i]==0);
  }

  // Session owns world projection only within a bound frame.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,4,8));
    NativeCpuSession session;
    require(!session.beginWorld(picture,150));
    require(session.beginFrame(picture,12,6));
    require(!session.beginWorld(picture,100));
    require(session.beginWorld(picture,150));
    require(ScopedRenderTarget::expandedWorld(picture));
    rejects([&]{session.beginWorld(picture,150);});
    session.endWorld();
    require(!ScopedRenderTarget::expandedWorld(picture));
    require(session.beginWorld(picture,150));
    session.endFrame();
    require(!ScopedRenderTarget::expandedWorld(picture));
    require(session.beginFrame(picture,12,6));
    require(!ScopedRenderTarget::expandedWorld(picture));
    session.endFrame();
  }

  // Only a bound, full-root native zoom world pass bypasses stock clipping.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,4,8));
    NativeCpuTarget native(picture,12,6);
    require(!ScopedRenderTarget::expandedWorld(picture));
    ScopedRenderTarget binding(picture,native,ScopedRenderTarget::Kind::nativeCpu);
    require(!ScopedRenderTarget::expandedWorld(picture));
    {
      NativeCpuTarget::WorldPass stock(native,100);
      require(!ScopedRenderTarget::expandedWorld(picture));
      rejects([&]{NativeCpuTarget::WorldPass nested(native,150);});
    }
    {
      NativeCpuTarget::WorldPass zoom(native,150);
      require(ScopedRenderTarget::expandedWorld(picture));
      require(!ScopedRenderTarget::expandedWorld(picture.subview({0,0,4,4})));
      SurfaceView unrelated(std::make_shared<SurfaceStorage>(8,4,8));
      require(!ScopedRenderTarget::expandedWorld(unrelated));
    }
    require(!ScopedRenderTarget::expandedWorld(picture));
  }

  // One physical indexed target: zoomed world, then stock-space HUD.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,4,8));
    NativeCpuTarget native(picture,12,6);
    Command clear(Operation::clear,picture); clear.color=3;
    Command fill(Operation::rectangle,picture); fill.color=7;
    {
      NativeCpuTarget::WorldPass world(native,150);
      native.execute(clear);
      fill.area={-2,-1,2,6}; native.execute(fill);
      fill.area={8,-1,2,6}; native.execute(fill);
      for(int y=0;y<6;++y) {
        require(native.view().cpuRead()[y*12]==7);
        require(native.view().cpuRead()[y*12+11]==7);
        require(native.view().cpuRead()[y*12+6]==3);
      }
      rejects([&]{native.captureView(picture);});
      rejects([&]{NativeCpuTarget::WorldPass nested(native,150);});
    }
    fill.area={0,0,2,2}; fill.color=9; native.execute(fill);
    for(int y=0;y<3;++y) for(int x=0;x<3;++x)
      require(native.view().cpuRead()[y*12+x]==9);
    require(native.view().cpuRead()[3]==3);
    require(native.captureView(picture).size()==32);
  }

  // Zoom changes only world extent and preserves the center of the physical output.
  {
    const auto stock=zoom_extent(320,200,100);
    const auto zoom=zoom_extent(320,200,150);
    const auto wide=zoom_extent(480,200,150);
    require(stock.width==320&&stock.height==200);
    require(zoom.width==480&&zoom.height==300);
    require(zoom.extraX16()==80*65536LL&&zoom.extraY16()==50*65536LL);
    require(wide.width==720&&wide.height==300);
    require(zoom_extent(320,200,125).width==400);
    require(zoom_extent(320,200,0).percent==100);
    require(zoom_extent(320,200,200).percent==150);
    require(!zoom_extent(0,200,150).valid());
    require(!zoom_extent(32767,200,150).valid());
    const auto odd=zoom_extent(321,201,101);
    require(odd.width==324&&odd.height==203);
    require(odd.extraX16()==98304&&odd.gatherExtraX()==2);
    for(int native : {640,1080,1920,3840}) {
      require(project_zoom_edge(160*65536LL,320,480,native)==native*32768LL);
      require(project_zoom_edge(-80*65536LL,320,480,native)==0);
      require(project_zoom_edge(400*65536LL,320,480,native)==native*65536LL);
      require(unproject_zoom_edge(native*32768LL,320,480,native)==160*65536LL);
      require(unproject_zoom_edge(0,320,480,native)==-80*65536LL);
      require(project_zoom_edge(30*65536LL,320,320,native)==
              project_edge(30*65536LL,320,native));
      // HUD positions still project in the stock coordinate system.
      require(project_zoom_edge(0,320,480,native)>project_edge(0,320,native));
    }
  }

  // Prediction is opt-in and cannot run outside a single timed local tick.
  {
    PredictionEligibility p;
    require(!prediction_allowed(p));
    p.requested=p.timed=p.consecutive=p.local_ship=p.focused=p.supported_motion=true;
    p.tick_duration=0.03125;
    require(prediction_allowed(p));
    p.elapsed=p.tick_duration; require(prediction_allowed(p));
    p.elapsed=0.04; require(!prediction_allowed(p));
    p.elapsed=-0.01; require(!prediction_allowed(p));
    p.elapsed=0.01;
    for(auto flag : {&PredictionEligibility::demo,&PredictionEligibility::network,
                     &PredictionEligibility::paused,&PredictionEligibility::menu}) {
      p.*flag=true; require(!prediction_allowed(p)); p.*flag=false;
    }
    for(auto flag : {&PredictionEligibility::requested,&PredictionEligibility::timed,
                     &PredictionEligibility::consecutive,&PredictionEligibility::local_ship,
                     &PredictionEligibility::focused,&PredictionEligibility::supported_motion}) {
      p.*flag=false; require(!prediction_allowed(p)); p.*flag=true;
    }
    require(prediction_fraction(-1,1)==0);
    require(prediction_fraction(1,0)==0);
    require(prediction_fraction(2,1)==1);
    require(prediction_fraction(0.25,1)==0.25);
    require(prediction_position(-65536,65536,0.25)==-32768);
    require(prediction_position(65536,-65536,0.25)==32768);
    require(prediction_position(10,20,-1)==10);
    require(prediction_position(10,20,2)==20);
    // Ship and camera retain their relative offset for equal motion.
    require(prediction_position(65536,131072,0.5)-
            prediction_position(-65536,0,0.5)==131072);
  }

  // Dithered night mask side strips preserve their mirrored edge pattern.
  {
    const int columns[]={0,1,2,3,4,3,2,1,2,3,4,3,2};
    for(int i=0;i<13;++i) require(night_edge_column(i)==columns[i]);
    // Adjacent logical strips must cover the native picture once, even
    // when their physical widths alternate at noninteger drawable scale.
    SurfaceView picture(std::make_shared<SurfaceStorage>(8,2,10));
    NativeCpuTarget native(picture,13,5);
    Command clear(Operation::clear,picture); clear.color=10;
    native.execute(clear);
    for(int x=0;x<8;++x) {
      auto strip=picture.subview({x,0,1,2});
      Command effect(Operation::effect,strip);
      effect.area={0,0,1,2};
      effect.lut.resize(256);
      for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+1);
      native.execute(effect);
    }
    for(int i=0;i<65;++i) require(native.view().cpuRead()[i]==11);
    for(int i=0;i<20;++i) require(picture.cpuRead()[i]==0);
  }
  // Weather interpolation: exact endpoints, signed motion, seam and respawn.
  require(weather_anchor(10,3,0,320)==7);
  require(weather_anchor(10,3,0.5,320)==8.5);
  require(weather_anchor(10,3,1,320)==10);
  require(weather_anchor(10,-3,0.5,320)==11.5);
  require(weather_anchor(0,1,0.5,320)==319.5);
  require(weather_anchor(319,-1,0.5,320)==319.5);
  require(weather_anchor(1,642,0,320)==319);
  require(weather_anchor(87,0,0.25,320)==87);
  require(weather_anchor(10,3,-1,320)==7);
  require(weather_anchor(10,3,2,320)==10);
  // Fractional dot moves on the physical grid, without moving logical data.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuTarget native(picture,16,8);
    Command dot(Operation::rectangle,picture);
    dot.coordinates=Coordinates::fractional16;
    dot.x16=residual_fixed(weather_anchor(2,1,0.5,4));
    dot.y16=residual_fixed(weather_anchor(1,1,0.5,2));
    dot.w16=dot.h16=65536; dot.color=9;
    native.execute(dot);
    for(int y=0;y<8;++y) for(int x=0;x<16;++x)
      require(native.view().cpuRead()[y*16+x]==
              (x>=6&&x<10&&y>=2&&y<6?9:0));
    for(int i=0;i<12;++i) require(picture.cpuRead()[i]==0);
  }
  // A one-unit weather dot crossing both periodic seams must preserve all
  // sixteen physical pixels at 4x, including the opposite corner.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuTarget native(picture,16,8);
    weather_repeats(3.5,4,-1,4,[&](double x) {
      weather_repeats(1.5,2,-1,2,[&](double y) {
        Command dot(Operation::rectangle,picture);
        dot.coordinates=Coordinates::fractional16;
        dot.x16=residual_fixed(x); dot.y16=residual_fixed(y);
        dot.w16=dot.h16=65536; dot.color=9;
        native.execute(dot);
      });
    });
    for(int y=0;y<8;++y) for(int x=0;x<16;++x)
      require(native.view().cpuRead()[y*16+x]==
              ((x<2||x>=14)&&(y<2||y>=6)?9:0));
    for(int i=0;i<12;++i) require(picture.cpuRead()[i]==0);
  }
  // Fractional sprite: two rows, [covered 0, transparent, covered 7],
  // [covered 9, covered 9, transparent]. Distinct coverage and index zero.
  {
    auto storage=std::make_shared<SurfaceStorage>(10,8,13);
    SurfaceView full(storage);
    auto v=full.subview({1,1,8,6});
    CpuBackend backend;
    Command sprite(Operation::sprite,v);
    sprite.coordinates=Coordinates::fractional16;
    sprite.texelWidth=3; sprite.rows=2;
    sprite.definition={12,0,2,0,0,0,255,255,0,1,0,255,255,7,
                       7,0,1,0,0,0,254,255,9,255,255};
    // Each texel spans 2.5 by 1.5 drawable pixels.
    sprite.x16=-32768; sprite.y16=16384;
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
    tile.coordinates=Coordinates::fractional16;
    tile.texelWidth=tile.rows=1; tile.definition={7,0,1,0,0,0,255,255,0,255,255};
    tile.mode=3; tile.lut.resize(256);
    for(int i=0;i<256;++i) tile.lut[i]=uint8_t(i+1);
    tile.x16=32768; tile.y16=0; tile.w16=163840; tile.h16=65536;
    Queue tiles; tiles.submit(tile); tile.x16+=tile.w16; tiles.submit(tile);
    tiles.flush(backend);
    for(int x=0;x<8;++x) require(v.cpuRead()[x]==(x<5?1:0));
    auto before=ScopedRenderTarget::capture(full);
    tile.definition.pop_back();
    rejects([&]{backend.execute(tile);});
    require(ScopedRenderTarget::capture(full)==before);
    tile.mode=4;
    rejects([&]{backend.execute(tile);});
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
    rect.coordinates=Coordinates::fractional16;
    rect.x16=-32768; rect.y16=32768; rect.w16=4*65536; rect.h16=2*65536;
    rect.color=7; rect.clip={1,0,4,3};
    q.submit(rect);
    Command effect=rect; effect.op=Operation::effect;
    effect.x16=2*65536+32768; effect.w16=65536;
    effect.lut.resize(256);
    for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+1);
    q.submit(effect);
    Command glyph(Operation::glyph,v);
    glyph.coordinates=Coordinates::fractional16;
    glyph.x16=32768; glyph.y16=32768; glyph.w16=3*65536; glyph.h16=2*65536;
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
  // Fractional rectangles clip after native projection, including LUT seams.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuTarget native(picture,8,4);
    Command clear(Operation::clear,picture); clear.color=2; native.execute(clear);
    Command rect(Operation::rectangle,picture);
    rect.coordinates=Coordinates::fractional16;
    rect.x16=-32768; rect.y16=0; rect.w16=131072; rect.h16=65536;
    rect.color=9; native.execute(rect);
    Command effect=rect; effect.op=Operation::effect;
    effect.x16=98304; effect.w16=65536;
    effect.lut.resize(256);
    for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+1);
    native.execute(effect);
    for(int y=0;y<4;++y) for(int x=0;x<8;++x)
      require(native.view().cpuRead()[y*8+x]==
              (y<2?(x<3?9:x<5?3:2):2));
  }
  // 4x3 logical picture, 7x5 physical pixels; nested views meet at x=3.
  {
    auto picture=std::make_shared<SurfaceStorage>(4,3,6);
    SurfaceView p(picture);
    NativeCpuTarget native(p,7,5);
    Command clear(Operation::clear,p); clear.color=19; native.execute(clear);
    Command left(Operation::rectangle,p.subview({0,0,2,3}));
    left.area={0,0,2,3}; left.color=4; native.execute(left);
    Command right(Operation::rectangle,p.subview({2,0,2,3}));
    right.area={0,0,2,3}; right.color=8; native.execute(right);
    for(int y=0;y<5;++y) for(int x=0;x<7;++x)
      require(native.view().cpuRead()[y*7+x]==(x<3?4:8));
    Command sprite(Operation::sprite,p);
    sprite.coordinates=Coordinates::fractional16;
    sprite.x16=32768; sprite.y16=0; sprite.w16=65536; sprite.h16=65536;
    sprite.texelWidth=sprite.rows=1;
    sprite.definition={7,0,1,0,0,0,255,255,0,255,255};
    native.execute(sprite);
    require(native.view().cpuRead()[0]==4 && native.view().cpuRead()[1]==0 &&
            native.view().cpuRead()[2]==0 && native.view().cpuRead()[3]==8);
    for(int i=0;i<18;++i) require(picture->cpuRead()[i]==0);
    Command copy(Operation::copy,p);
    rejects([&]{native.execute(copy);});
    // Independent source is sampled directly, not through the legacy root.
    SurfaceView external(std::make_shared<SurfaceStorage>(2,1,3));
    external.cpuWrite()[0]=11; external.cpuWrite()[1]=0;
    copy.source=external; copy.sourceArea={0,0,2,1}; copy.area={0,2,2,1};
    copy.transparent=0; copy.copyOrder=CopyOrder::legacyRows;
    native.execute(copy);
    require(native.view().cpuRead()[4*7]==11 &&
            native.view().cpuRead()[4*7+2]==4);
    Command sampled(Operation::sampledEffect,p);
    sampled.area={2,1,2,1}; sampled.sourceArea={0,2,1,1};
    sampled.lut.resize(256);
    for(int i=0;i<256;++i) sampled.lut[i]=uint8_t(i+1);
    native.execute(sampled);
    require(native.view().cpuRead()[2*7+4]==12);
    // Snapshot alias must observe the native pixels, not the untouched picture.
    copy.source=p; copy.sourceArea={0,2,2,1}; copy.area={2,2,2,1};
    copy.copyOrder=CopyOrder::snapshot; copy.transparent=-1;
    native.execute(copy);
    require(native.view().cpuRead()[4*7+3]==11);
    copy.copyOrder=CopyOrder::legacyRows;
    native.execute(copy);
    require(native.view().cpuRead()[4*7+3]==11);
    Command unrelated(Operation::clear,SurfaceView(std::make_shared<SurfaceStorage>(4,3,4)));
    rejects([&]{native.execute(unrelated);});
    rejects([&]{NativeCpuTarget oversized(p,32767,32767);});
  }
  // A downscaled alias source can have no physical coverage. Invisible
  // destinations are harmless; visible destinations must reject atomically.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,4,6));
    NativeCpuTarget native(picture,2,2);
    auto physical=native.view();
    std::memset(physical.cpuWrite(),37,4);
    Command copy(Operation::copy,picture);
    copy.sourceArea={1,0,1,1};
    copy.area={0,-4,4,2};
    native.execute(copy);
    copy.area={-4,0,2,4};
    native.execute(copy);
    copy.area={0,0,4,4};
    rejects([&]{native.execute(copy);});
    for(int i=0;i<4;++i) require(physical.cpuRead()[i]==37);
    for(int i=0;i<24;++i) require(picture.cpuRead()[i]==0);
  }
  // Fractional overlapping copies: opaque rows snapshot independently;
  // keyed copies observe earlier writes within the same row.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuTarget native(picture,7,3);
    auto physical=native.view();
    Command copy(Operation::copy,picture);
    copy.area={1,0,3,1}; copy.sourceArea={0,0,3,1};
    copy.copyOrder=CopyOrder::legacyRows;
    for(int keyed : {0,1}) {
      for(int x=0;x<7;++x) physical.cpuWrite()[x]=uint8_t(x+1);
      copy.keyedCopy=keyed!=0;
      native.execute(copy);
      // Destination centers sample source columns 0,1,2,3,4.
      const int opaque[]={1,2,1,2,3,4,5};
      const int ordered[]={1,2,1,2,1,2,1};
      for(int x=0;x<7;++x)
        require(physical.cpuRead()[x]==(keyed?ordered[x]:opaque[x]));
    }
  }
  // Ordered shadow reads see previous writes, not a snapshot.
  {
    SurfaceView v(std::make_shared<SurfaceStorage>(6,2,8));
    for(int i=0;i<6;++i) v.cpuWrite()[i]=uint8_t(i+1);
    Command shadow(Operation::sprite,v);
    shadow.coordinates=Coordinates::fractional16;
    shadow.mode=4; shadow.texelWidth=2; shadow.rows=1;
    shadow.definition={7,0,1,0,0,0,254,255,0,255,255};
    shadow.x16=65536; shadow.w16=4*65536; shadow.h16=65536;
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
    shadow.x16=0; shadow.y16=65536; shadow.w16=4*65536; shadow.h16=2*65536;
    shadow.clip={0,0,6,3}; shadow.shadowOffset=-7;
    shadow.definition={8,0,1,0,0,0,2,0,7,8,255,255};
    cpu.execute(shadow);
    require(a.cpuRead()[16]==2 && a.cpuRead()[17]==12);
    require(a.cpuRead()[18]==4 && a.cpuRead()[19]==14);
  }
  // Native shadow: picture displacement is independent of the padded stride.
  {
    SurfaceView p(std::make_shared<SurfaceStorage>(4,2,7));
    NativeCpuTarget native(p,8,4);
    Command clear(Operation::clear,p); clear.color=9; native.execute(clear);
    Command seed(Operation::rectangle,p); seed.area={0,0,1,2}; seed.color=3;
    native.execute(seed);
    Command shadow(Operation::sprite,p);
    shadow.mode=4; shadow.area={1,0,2,1}; shadow.rows=1; shadow.scale=1;
    shadow.definition={7,0,1,0,0,0,254,255,0,255,255};
    shadow.shadowDisplacement=true; shadow.shadowDx=-1; shadow.shadowDy=0;
    shadow.shadowOffset=-1;
    native.execute(shadow);
    for(int y=0;y<4;++y) for(int x=0;x<8;++x)
      require(native.view().cpuRead()[y*8+x]==(x<2 || (y<2 && x<6)?3:9));
    // A half-picture-pixel geometry shift moves the native shadow by one
    // physical pixel. Ordered reads still observe earlier writes.
    native.execute(clear); native.execute(seed);
    shadow.coordinates=Coordinates::fractional16;
    shadow.x16=98304; shadow.y16=0;
    shadow.w16=131072; shadow.h16=65536; shadow.texelWidth=2;
    {
      ScopedRenderTarget bind(p,native,ScopedRenderTarget::Kind::nativeCpu);
      CpuBackend cpu;
      ScopedRenderTarget::execute(shadow,cpu);
    }
    for(int y=0;y<4;++y) for(int x=0;x<8;++x)
      require(native.view().cpuRead()[y*8+x]==
              (x<2 || (y<2 && (x==3 || x==5))?3:9));
    shadow.shadowDisplacement=false;
    rejects([&]{native.execute(shadow);});
    for(int i=0;i<14;++i) require(p.cpuRead()[i]==0);
  }
  // Native shadow at 7/4 horizontal and 3/2 vertical scale.
  // A one-picture-pixel displacement rounds to two physical pixels.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,7));
    NativeCpuTarget native(picture,7,3);
    Command clear(Operation::clear,picture); clear.color=9;
    native.execute(clear);
    Command seed(Operation::rectangle,picture);
    seed.area={0,0,1,2}; seed.color=3;
    native.execute(seed);
    Command shadow(Operation::sprite,picture);
    shadow.mode=4; shadow.area={1,0,2,1}; shadow.rows=1; shadow.scale=1;
    shadow.definition={7,0,1,0,0,0,254,255,0,255,255};
    shadow.shadowDisplacement=true; shadow.shadowDx=-1;
    native.execute(shadow);
    for(int y=0;y<3;++y) for(int x=0;x<7;++x)
      require(native.view().cpuRead()[y*7+x]==
              (x<2 || (y==0&&x<5)?3:9));
    // Clip away the first two destination columns of the picture.
    native.execute(clear); native.execute(seed);
    shadow.clip={2,0,2,2};
    native.execute(shadow);
    for(int y=0;y<3;++y) for(int x=0;x<7;++x)
      require(native.view().cpuRead()[y*7+x]==
              (x<2 || (y==0&&x==3)?3:9));
    // Invalid source must not partially modify a previously valid image.
    const auto before=native.capturePhysicalView(picture);
    shadow.clip={0,0,4,2}; shadow.shadowDx=-2;
    rejects([&]{native.execute(shadow);});
    require(native.capturePhysicalView(picture)==before);
    for(int i=0;i<14;++i) require(picture.cpuRead()[i]==0);
  }
  // Scoped CPU dispatch redirects only the bound picture root.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    SurfaceView independent(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuTarget native(picture,8,4);
    CpuBackend cpu;
    {
      ScopedRenderTarget bind(picture,native,ScopedRenderTarget::Kind::nativeCpu);
      require(ScopedRenderTarget::active() && ScopedRenderTarget::nativeCpuActive());
      require(ScopedRenderTarget::owns(picture));
      rejects([&]{ScopedRenderTarget::legacyRead(picture);});
      rejects([&]{ScopedRenderTarget::legacyWrite(picture.subview({1,0,2,2}));});
      ScopedRenderTarget::legacyWrite(independent)[0]=5;
      require(ScopedRenderTarget::legacyRead(independent)[0]==5);
      Command fill(Operation::rectangle,picture.subview({1,0,2,2}));
      fill.area={0,0,2,2}; fill.color=7;
      ScopedRenderTarget::execute(fill,cpu);
      require(native.view().cpuRead()[2]==7 && native.view().cpuRead()[5]==7);
      require(native.view().cpuRead()[1]==0 && native.view().cpuRead()[6]==0);
      require(picture.cpuRead()[1]==0);
      require(ScopedRenderTarget::sample(picture,1,0)==7);
      require(ScopedRenderTarget::sample(picture.subview({1,0,2,2}),1,1)==7);
      require(ScopedRenderTarget::sample(picture,0,0)==0);
      const auto child=picture.subview({1,0,2,2});
      const auto physical=ScopedRenderTarget::physicalCaptureBounds(child);
      require(physical.w==4 && physical.h==4);
      require(ScopedRenderTarget::capturePhysical(child)==std::vector<uint8_t>(16,7));
      require(ScopedRenderTarget::capture(child)==std::vector<uint8_t>(4,7));
      const auto entire=ScopedRenderTarget::capturePhysical(picture);
      require(entire.size()==32 && entire[0]==0 && entire[2]==7 && entire[7]==0);
      require(ScopedRenderTarget::capture(picture)==
              std::vector<uint8_t>({0,7,7,0,0,7,7,0}));
      require(ScopedRenderTarget::capture(picture.subview({1,0,2,2}))==
              std::vector<uint8_t>({7,7,7,7}));
      require(ScopedRenderTarget::capture(native.view()).size()==32);
      const auto presented=ScopedRenderTarget::cpuPresentation(picture);
      require(presented.aliases(native.view()) && presented.rect.w==8 && presented.rect.h==4);
      require(presented.cpuRead()[2]==7 && presented.cpuRead()[6]==0);
      rejects([&]{ScopedRenderTarget::cpuPresentation(child);});
      rejects([&]{ScopedRenderTarget::cpuPresentation(independent);});
      rejects([&]{native.captureView(independent);});
      rejects([&]{ScopedRenderTarget::sample(picture,4,0);});
      Command clear(Operation::clear,independent); clear.color=4;
      ScopedRenderTarget::execute(clear,cpu);
      require(independent.cpuRead()[0]==4);
      require(ScopedRenderTarget::sample(independent,0,0)==4);
      Command read(Operation::copy,independent);
      read.source=picture; read.area={0,0,1,1}; read.sourceArea={0,0,1,1};
      rejects([&]{ScopedRenderTarget::execute(read,cpu);});
      rejects([&]{ScopedRenderTarget nested(picture,native,ScopedRenderTarget::Kind::nativeCpu);});
    }
    require(!ScopedRenderTarget::active() && !ScopedRenderTarget::nativeCpuActive());
    rejects([&]{ScopedRenderTarget::cpuPresentation(picture);});
    ScopedRenderTarget::legacyWrite(picture)[0]=6;
    require(ScopedRenderTarget::legacyRead(picture)[0]==6);
    Command clear(Operation::clear,picture); clear.color=2;
    ScopedRenderTarget::execute(clear,cpu);
    require(picture.cpuRead()[0]==2 && native.view().cpuRead()[2]==7);
  }
  // Mode-local target reuse, resize and zero-sized drawable suspension.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuSession session;
    CpuBackend cpu;
    require(session.prepare(picture,8,4));
    require(!session.prepare(picture,8,4));
    require(session.beginFrame(picture,8,4));
    Command clear(Operation::clear,picture); clear.color=13;
    ScopedRenderTarget::execute(clear,cpu);
    const auto old=ScopedRenderTarget::cpuPresentation(picture);
    require(old.cpuRead()[0]==13);
    rejects([&]{session.prepare(picture,9,5);});
    rejects([&]{session.beginFrame(picture,8,4);});
    session.endFrame();
    require(!ScopedRenderTarget::active());
    require(!session.beginFrame(picture,0,0));
    require(!ScopedRenderTarget::active());
    rejects([&]{session.prepare(picture,32767,32767);});
    require(session.beginFrame(picture,8,4));
    require(ScopedRenderTarget::cpuPresentation(picture).aliases(old));
    require(old.cpuRead()[0]==0);
    session.endFrame();
    require(session.beginFrame(picture,8,4,23));
    require(ScopedRenderTarget::capturePhysical(picture)==std::vector<uint8_t>(32,23));
    Command patch(Operation::rectangle,picture);
    patch.area={0,0,1,1}; patch.color=7;
    ScopedRenderTarget::execute(patch,cpu);
    require(old.cpuRead()[0]==7 && old.cpuRead()[31]==23);
    session.endFrame();
    require(session.prepare(picture,9,5));
    require(session.beginFrame(picture,9,5));
    const auto resized=ScopedRenderTarget::cpuPresentation(picture);
    require(!resized.aliases(old) && resized.rect.w==9 && resized.rect.h==5);
    require(resized.cpuRead()[0]==0);
    require(old.cpuRead()[0]==7 && picture.cpuRead()[0]==0);
    session.reset();
    require(!ScopedRenderTarget::active());
    require(session.prepare(picture,9,5));
    SurfaceView replacement(std::make_shared<SurfaceStorage>(4,2,6));
    require(session.prepare(replacement,9,5));
  }
  // Explicit transition copies completed pixels once, preserving padding.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    std::memset(picture.cpuWrite(),99,12);
    NativeCpuSession session;
    require(session.beginFrame(picture,7,5,23));
    rejects([&]{session.restoreLegacy(picture);});
    session.endFrame(false);
    require(!session.restoreLegacy(picture) && picture.cpuRead()[0]==99);
    require(session.beginFrame(picture,7,5,17));
    session.endFrame(true);
    require(picture.cpuRead()[0]==99);
    require(session.restoreLegacy(picture));
    for(int y=0;y<2;++y) for(int x=0;x<6;++x)
      require(picture.cpuRead()[y*6+x]==(x<4?17:99));
    require(!session.restoreLegacy(picture));
    require(session.beginFrame(picture,7,5,31));
    session.endFrame(true);
    SurfaceView unrelated(std::make_shared<SurfaceStorage>(4,2,6));
    rejects([&]{session.restoreLegacy(unrelated);});
    session.reset();
    require(!session.restoreLegacy(picture));
  }
  // Zero-sized drawable suspension must invalidate the completed snapshot
  // before any fallback drawing, even if no legacy submission takes place.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuSession session;
    for(int axis=0;axis<3;++axis) {
      require(session.beginFrame(picture,7,5,31));
      const auto physical=ScopedRenderTarget::cpuPresentation(picture);
      session.endFrame(true);
      require(!session.beginFrame(picture,axis==1?7:0,axis==2?5:0));
      require(!ScopedRenderTarget::active());
      std::memset(picture.cpuWrite(),77,12);
      require(!session.restoreLegacy(picture));
      for(int i=0;i<12;++i) require(picture.cpuRead()[i]==77);
      require(session.beginFrame(picture,7,5,42));
      require(ScopedRenderTarget::cpuPresentation(picture).aliases(physical));
      session.endFrame(true);
      require(session.restoreLegacy(picture));
      for(int y=0;y<2;++y) for(int x=0;x<6;++x)
        require(picture.cpuRead()[y*6+x]==(x<4?42:77));
    }
  }
  // A later legacy presentation supersedes the previously completed native frame.
  {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,2,6));
    NativeCpuSession session;
    require(session.beginFrame(picture,7,5,31));
    session.endFrame(true);
    std::memset(picture.cpuWrite(),77,12);
    session.invalidateCompleted();
    require(!session.restoreLegacy(picture));
    for(int i=0;i<12;++i) require(picture.cpuRead()[i]==77);
    // Reuse of the allocation must still allow a later successful transition.
    require(session.beginFrame(picture,7,5,42));
    session.endFrame(true);
    require(session.restoreLegacy(picture));
    for(int y=0;y<2;++y) for(int x=0;x<6;++x)
      require(picture.cpuRead()[y*6+x]==(x<4?42:77));
  }
  // Non-integer and downscaled capture uses the same center mapping as reads.
  for(int width : {3,7}) {
    SurfaceView picture(std::make_shared<SurfaceStorage>(4,3,6));
    NativeCpuTarget native(picture,width,5);
    auto physical=native.view();
    for(int y=0;y<5;++y) for(int x=0;x<width;++x)
      physical.cpuWrite()[y*width+x]=uint8_t(y*width+x+1);
    auto sub=picture.subview({1,1,3,2});
    const auto captured=native.captureView(sub);
    require(captured.size()==6);
    for(int y=0;y<2;++y) for(int x=0;x<3;++x) {
      const int px=((2*(x+1)+1)*width)/8;
      const int py=((2*(y+1)+1)*5)/6;
      require(captured[y*3+x]==physical.cpuRead()[py*width+px]);
      require(captured[y*3+x]==native.sampleView(sub,x,y));
    }
    require(picture.cpuRead()[0]==0);
  }
  // Compare every stock picture center against an independent rational
  // projection, including nested views, odd output dimensions and zoom.
  for(int w : {1,3,7,13}) for(int h : {1,5,9}) {
    SurfaceView picture(std::make_shared<SurfaceStorage>(5,3,8));
    NativeCpuTarget native(picture,w,h);
    auto physical=native.view();
    for(int i=0;i<w*h;++i) physical.cpuWrite()[i]=uint8_t(i+1);
    const auto nested=picture.subview({1,0,4,3}).subview({1,1,3,2});
    for(int percent : {100,125,150}) {
      NativeCpuTarget::WorldPass pass(native,percent);
      const int ew=(5*percent+50)/100,eh=(3*percent+50)/100;
      for(int y=0;y<3;++y) for(int x=0;x<5;++x) {
        const int px=(2*x+1+ew-5)*w/(2*ew);
        const int py=(2*y+1+eh-3)*h/(2*eh);
        require(native.sampleView(picture,x,y)==physical.cpuRead()[py*w+px]);
      }
      for(int y=0;y<2;++y) for(int x=0;x<3;++x)
        require(native.sampleView(nested,x,y)==native.sampleView(picture,x+2,y+1));
      rejects([&]{native.sampleView(nested,-1,0);});
      rejects([&]{native.sampleView(nested,0,2);});
    }
    for(int i=0;i<24;++i) require(picture.cpuRead()[i]==0);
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
  rejects([&]{ScopedRenderTarget::execute(Command(Operation::clear,SurfaceView(visual)),cpu);});
  visual->invalidateGpu(); require(visual->authority()==Authority::invalid);
}
