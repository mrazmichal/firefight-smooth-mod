#include "../source/engine/1sp/1sp_subpixel_record.h"
#include <array>
#include <cstdio>
#include <cstdlib>

using namespace ff_subpixel;
static void check(bool ok, const char* name) {
  if (!ok) { std::fprintf(stderr,"subpixel: %s failed\n",name); std::exit(1); }
}
static bool near(double a,double b) { return std::abs(a-b)<1e-9; }
static void capture_vectors() {
  constexpr int w=32,h=16,pitch=36;
  std::array<std::uint8_t,pitch*h> screen{};
  std::array<std::uint8_t,256> shadow{};
  std::array<std::uint8_t,65536> tsp{};
  for (unsigned i=0;i<256;++i) {
    shadow[i]=static_cast<std::uint8_t>(i/2);
    for (unsigned j=0;j<256;++j) tsp[i*256+j]=static_cast<std::uint8_t>((3*i+j)/4);
  }
  Target root{screen.data(),w,h,pitch,0,0};
  set_backend_available(true);
  reset_statistics();
  check(begin(root),"begin capture");
  // An opaque ground layer, a different parallax layer, and a destination shadow.
  Target ground=root; ground.dx=.25;
  rectangle(ground,0,0,w,h,Operation::opaque,40);
  for (int y=0;y<h;++y) for (int x=0;x<w;++x) screen[y*pitch+x]=40;
  Target front=root; front.dx=.75; front.dy=.25;
  rectangle(front,15,1,4,4,Operation::transparency70,200,tsp.data());
  for (int y=1;y<5;++y) for (int x=15;x<19;++x)
    screen[y*pitch+x]=tsp[200*256+screen[y*pitch+x]];
  Target shade=root; shade.dx=-.25;
  rectangle(shade,16,0,2,h,Operation::destination_tool,0,shadow.data());
  for (int y=0;y<h;++y) for (int x=16;x<18;++x) screen[y*pitch+x]=shadow[screen[y*pitch+x]];
  // Palette index zero is opaque, not the transparent sentinel.
  rectangle(root,0,0,1,1,Operation::opaque,0); screen[0]=0;
  finish(root);
  check(ready(),"capture parity");
  const auto& f=frame();
  check(f.sample(15.5,1.5)==40,"independent foreground edge");
  check(f.sample(15.9,1.5)==80,"shifted translucency plus shadow");
  check(f.sample(18.5,1.5)==160,"translucency outside shadow");
  check(f.sample(.5,.5)==0,"opaque zero");
  auto unbinned=f; unbinned.bins.clear();
  for (int y=0;y<h*4;++y) for (int x=0;x<w*4;++x)
    check(f.sample((x+.5)/4,(y+.5)/4)==unbinned.sample((x+.5)/4,(y+.5)/4),"tile bin order");
  for (int y=0;y<h;++y) for (int x=0;x<w;++x)
    check(f.sample(x+.5,y+.5,false)==screen[y*pitch+x],"integer replay parity");

  // RLE literal with a transparent hole, plus repeated run, mirrored vertically.
  // row 1: len 8, one run, skip 1, literal count 2, indices 0, 77
  // row 2: len 7, one run, skip 0, fill count -2, index 99
  const std::uint8_t def[]={8,0,1,0,1,0,2,0,0,77,7,0,1,0,0,0,254,255,99,255,255};
  screen.fill(12);
  check(begin(root),"begin RLE");
  sprite(root,4,4,3,2,1,true,def,0,nullptr);
  screen[4*pitch+4]=99; screen[4*pitch+5]=99;
  screen[5*pitch+5]=0; screen[5*pitch+6]=77;
  finish(root);
  check(ready(),"mirrored RLE parity");
  check(frame().sample(4.5,5.5)==12,"RLE uncovered");
  check(frame().sample(5.5,5.5)==0,"RLE opaque zero");

  // Copy and font are ordered opaque writes; padding is not part of the frame.
  screen.fill(12);
  check(begin(root),"begin copy/font");
  const std::uint8_t source[]={0,1,2,3};
  copy(root,1,1,2,2,source,2,0);
  screen[pitch+2]=1; screen[2*pitch+1]=2; screen[2*pitch+2]=3;
  const unsigned short glyph[]={1,2};
  font(screen.data()+3*pitch+4,pitch,glyph,2,1,99);
  screen[3*pitch+4]=99; screen[4*pitch+5]=99;
  finish(root);
  check(ready(),"copy/font parity");

  check(begin(root),"begin mismatch");
  screen[0]^=1; // an unrecorded direct write must select the legacy image.
  finish(root);
  check(!ready(),"fail closed on unknown write");
  note_presented(true);
  const auto stats=statistics();
  check(stats.attempted==4&&stats.matched==3&&stats.fallback==1&&stats.presented==1,"capture statistics");
  cancel();
  set_backend_available(false);
  check(!begin(root),"disabled backend");

  // Repeated identical definitions must share bitmap storage even at distinct
  // positions, while changed bytes must never alias the old command.
  set_backend_available(true);
  reset_statistics();
  screen.fill(12);
  check(begin(root),"begin bitmap reuse");
  std::uint8_t changing[]={7,0,1,0,0,0,255,255,77,255,255};
  sprite(root,1,1,1,1,1,false,changing,0,nullptr);
  sprite(root,2,1,1,1,1,false,changing,0,nullptr);
  changing[8]=99;
  sprite(root,3,1,1,1,1,false,changing,0,nullptr);
  screen[pitch+1]=77; screen[pitch+2]=77; screen[pitch+3]=99;
  finish(root);
  check(ready(),"bitmap reuse parity");
  check(frame().pixels.size()==2,"identical coverage stored once");
  check(frame().commands[0].params[2]==frame().commands[1].params[2],"shared offset");
  check(frame().commands[2].params[2]!=frame().commands[0].params[2],"mutated definition distinct");
  check(statistics().bitmap_reuses==1&&statistics().peak_bitmap_pixels==2,"bitmap reuse statistics");
  cancel();
  set_backend_available(false);
}

int main() {
  for (int scale : {2,4,6,8}) {
    for (double m : {0.0,0.25,0.5,1.0,1.5,-0.5}) {
      for (std::int64_t c=-131073;c<=131073;c+=127) {
        const auto v=plane_phase(c,scale,m);
        const double exact=static_cast<double>(c)/65536.0*scale*m;
        check(v.geometry_offset>=0 && v.geometry_offset<1,"residual range");
        check(near(50-v.raster_camera+v.geometry_offset,50-exact),"continuous geometry");
        check(near(v.sample_offset(),exact-v.raster_camera),"sampling sign");
      }
    }
  }
  for (std::int64_t c : {-65537,-65536,-65535,-1,0,1,65535,65536,65537}) {
    auto v=plane_phase(c,2,1);
    check(near(v.geometry_offset+ c/32768.0,v.raster_camera),"boundary");
  }
  auto a=plane_phase(81920,2,0.25), b=plane_phase(81920,2,1);
  check(!near(a.geometry_offset,b.geometry_offset),"independent phases");
  std::array<std::uint8_t,65536> table{};
  std::array<std::uint8_t,256> tool{};
  for (unsigned s=0;s<256;++s) {
    tool[s]=static_cast<std::uint8_t>(s/2);
    for (unsigned d=0;d<256;++d)
      table[s*256+d]=static_cast<std::uint8_t>((3*s+d)/4);
  }
  for (unsigned s=0;s<256;++s) for (unsigned d=0;d<256;++d) {
    check(apply(Operation::transparency70,s,d,table.data())==table[s*256+d],"tr70");
    check(apply(Operation::transparency30,s,d,table.data())==table[d*256+s],"tr30");
    check(apply(Operation::source_tool,s,d,tool.data())==tool[s],"source tool");
    check(apply(Operation::destination_tool,s,d,tool.data())==tool[d],"destination tool");
    check(apply(Operation::opaque,s,d)==s,"opaque");
    check(apply(Operation::uncovered,s,d)==d,"coverage");
  }
  auto dst=apply(Operation::opaque,0,99);
  dst=apply(Operation::transparency70,200,dst,table.data());
  dst=apply(Operation::destination_tool,0,dst,tool.data());
  check(dst==75,"ordered chain");
  auto rgb=mix({40,140,60},{200,180,100},0.25);
  check(near(rgb.r,80)&&near(rgb.g,150)&&near(rgb.b,70),"RGB interpolation");
  auto q=bilinear({0,0,0},{100,0,0},{0,100,0},{100,100,0},0.25,0.75);
  check(near(q.r,25)&&near(q.g,75)&&near(q.b,0),"bilinear");
  capture_vectors();
  std::puts("subpixel vectors passed");
}
