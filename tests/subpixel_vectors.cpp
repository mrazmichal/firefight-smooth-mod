#include "../source/engine/1sp/1sp_subpixel.h"
#include <array>
#include <cstdio>
#include <cstdlib>

using namespace ff_subpixel;
static void check(bool ok, const char* name) {
  if (!ok) { std::fprintf(stderr,"subpixel: %s failed\n",name); std::exit(1); }
}
static bool near(double a,double b) { return std::abs(a-b)<1e-9; }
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
  std::puts("subpixel vectors passed");
}
