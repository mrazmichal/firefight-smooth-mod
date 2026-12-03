#include "../source/engine/1ee/1ee_mouse_geometry.h"
#include "../source/engine/1ee/1ee_scan_match.h"
#include "1sp_viewport.h"
#include "1sp_visual_phase.h"
#include "1sp_gpu_effects.h"
#include "1sp_gpu_geometry.h"
#include "1sp_gpu_terrain_math.h"
#include <cmath>
#include <iostream>
#include <limits>
int main()
{
  using namespace ff_gpu;
  // At 8 drawable pixels per world unit, a quarter unit moves two pixels.
  const ViewTransform view{65536, -65536, 8, 8, 10, 20};
  const auto p = view.project(65536 + 16384, -65536 - 8192);
  if (p.x != 12 || p.y != 19) return 1;
  const ViewTransform moved{65536 + 4096, -65536, 8, 8, 10, 20};
  if (moved.project(65536 + 16384, -65536).x != 11.5) return 2;
  const ViewTransform large{INT64_MAX - 1, INT64_MIN, 65536, 65536, 0, 0};
  const auto q = large.project(INT64_MAX, INT64_MIN + 1);
  if (q.x != 1 || q.y != 1) return 3;
  const ViewTransform negative{INT64_MIN+1,INT64_MAX,65536,65536,0,0};
  const auto r=negative.project(INT64_MIN,INT64_MAX-1);
  if (r.x!=-1 || r.y!=-1) return 4;
  const ViewTransform wide{0,0,4,12,100,-20};
  const auto w=wide.project(-8192,16384);
  if (w.x!=99.5 || w.y!=-17) return 5;
  // Cross the full signed range without signed subtraction overflow.
  const ViewTransform extremes{INT64_MIN,INT64_MAX,1,1,0,0};
  const auto e=extremes.project(INT64_MAX,INT64_MIN);
  if (e.x!=281474976710656.0 || e.y!=-281474976710656.0) return 6;
  const auto a=effectCopyBounds(100,80,10,20,5,4,0,0);
  if(a.x!=9 || a.y!=55 || a.w!=7 || a.h!=6) return 7;
  const auto flip=effectCopyBounds(100,80,10,24,5,-4,0,0);
  if(flip.x!=a.x || flip.y!=a.y || flip.w!=a.w || flip.h!=a.h) return 8;
  const auto source=effectCopyBounds(100,80,10,20,5,4,-10,5);
  if(source.x!=0 || source.y!=60 || source.w!=6 || source.h!=6) return 9;
  const auto edge=effectCopyBounds(100,80,-3,78,8,5,0,0);
  if(edge.x!=0 || edge.y!=0 || edge.w!=6 || edge.h!=3) return 10;
  const auto off=effectCopyBounds(100,80,200,20,5,4,0,0);
  if(off.w || off.h) return 11;
  const auto frac=effectCopyBounds(100,80,10.25,20,5,4,0,0);
  if(frac.x!=9 || frac.y!=55 || frac.w!=8 || frac.h!=6) return 12;
  // Every potentially sampled texel must be inside the copied region.
  // Independent pixel-center oracle, with signed translations, mirrored
  // geometry, fractional positions and clipping at all four edges.
  for(int ix=-8;ix<=24;ix+=2) for(int iy=-8;iy<=24;iy+=2)
    for(int iw : {-13,-4,1,7,13}) for(int ih : {-11,-4,1,7,11})
      for(int dx : {-3,0,3}) for(int dy : {-2,0,2}) {
        const double x=ix/4.0,y=iy/4.0,w=iw/4.0,h=ih/4.0;
        const auto region=effectCopyBounds(6,5,x,y,w,h,dx,dy);
        if(region.x<0||region.y<0||region.w<0||region.h<0||
           region.x+region.w>6||region.y+region.h>5) return 68;
        for(int py=0;py<5;++py) for(int px=0;px<6;++px) {
          if(px+0.5<std::min(x,x+w)||px+0.5>std::max(x,x+w)||
             py+0.5<std::min(y,y+h)||py+0.5>std::max(y,y+h)) continue;
          const int sx=px+dx,sy=4-py+dy;
          if(sx<0||sx>=6||sy<0||sy>=5) continue;
          if(sx<region.x||sx>=region.x+region.w||
             sy<region.y||sy>=region.y+region.h) return 69;
        }
      }
  const auto small=effectCopyBounds(3456,2160,100.25,200.75,10.5,8.5,0,0);
  if(small.w!=13||small.h!=12) return 70;
  // A camera and object translating together must retain their exact
  // relative picture position, even when either gather anchor crosses zero.
  for(int k : {1,2,3,4}) for(int delta=-131072;delta<=131072;delta+=1024) {
    const std::int64_t camera=delta-32768, object=camera+90112;
    const int gather=int(std::floor(double(camera)/65536));
    const int anchor=int(std::floor(double(object)/65536));
    const auto residual=ff_render::object_origin_fixed(object,camera,2*k,anchor,gather);
    if(std::int64_t(2*k)*(anchor-gather)*65536+residual!=std::int64_t(2*k)*90112)
      return 210;
  }
  // A sprite on a unit-parallax tile shares its exact camera-relative
  // edge, independent of artwork scale and the legacy rounded shift.
  for(int k : {1,2,3,4}) for(int phase=-65536;phase<=65536;phase+=4096) {
    const int scale=2*k, gather=0, anchor=3, picture=400*k;
    const auto residual=ff_render::object_origin_fixed(3*65536,phase,scale,anchor,gather);
    const int rounded=int(std::floor(double(residual)/65536));
    const auto sprite=ff_render::exact_picture_origin(scale*anchor+rounded,rounded,residual);
    const auto terrain=std::int64_t(scale*anchor)*65536+
      ff_render::terrain_origin_fixed(phase,scale,1.0,gather);
    if(sprite!=terrain) return 211;
    const auto mirrored=ff_render::exact_picture_origin(picture-scale*anchor-rounded-k,
      rounded,residual,true);
    if(mirrored!=std::int64_t(picture-k)*65536-sprite) return 212;
    const auto edge=ff_render::project_edge(sprite,640*k,1728);
    if(edge!=ff_render::project_edge(std::int64_t(3*65536-phase)*2,640,1728))
      return 213;
    const auto a=ff_render::project_quad(terrain,0,k*65536,65536,640*k,picture,1728,1080);
    const auto b=ff_render::project_quad(terrain+k*65536,0,k*65536,65536,640*k,picture,1728,1080);
    if(a.x+a.w!=b.x || a.x!=edge) return 214;
  }
  // Each parallax layer rounds independently, not from a rounded camera.
  for(int k : {1,2,3,4}) for(int i=-257;i<=257;++i)
    for(double m : {0.0,0.125,0.25,0.5,0.75,1.0,1.5}) {
      const std::int64_t camera=std::int64_t(i)*4097;
      const int scale=2*k;
      const double expected=double(camera)*scale*m/65536.0;
      const int raster=ff_render::plane_camera_pixels(camera,scale,m);
      if(raster!=int(std::ceil(expected))) return 215;
      const int gather=int(std::floor(double(raster)/scale));
      const auto shift=ff_render::terrain_origin_fixed(camera,scale,m,gather);
      const auto actual=std::int64_t(scale)*gather*65536-shift;
      if(actual!=std::int64_t(expected*65536)) return 216;
    }
  // Exact periodic fog anchors: signed multi-period shifts and seam ties.
  for(int scale : {2,4,6,8}) for(int anchor : {-300,-100,-1,0,1,100,300})
    for(int turns=-4;turns<=4;++turns) for(int fraction : {-1,0,1,32768}) {
      const auto unit=std::int64_t(scale)*65536;
      const auto shift=std::int64_t(turns)*100*unit+fraction;
      const int wrapped=ff_render::wrap_fixed_anchor(anchor,100,scale,shift);
      const auto pos=wrapped*unit+shift;
      if(pos<0||pos>=100*unit||(wrapped-anchor)%100!=0) return 217;
    }
  // Native viewport math, independent of the CPU framebuffer scale.
  ViewTransform native{};
  for(int height : {1080,1440,2160}) {
    const int width=height*16/9;
    if(!drawable_view(65536,-65536,width,height,320,200,native)) return 13;
    const auto origin=native.project(65536,-65536);
    const auto corner=native.project(65536+320LL*65536,-65536+200LL*65536);
    if(origin.x!=0 || origin.y!=0 ||
       std::abs(corner.x-width)>1e-9 || std::abs(corner.y-height)>1e-9) return 14;
    const auto sub=native.project(65536+8192,-65536);
    if(std::abs(sub.x-width/2560.0)>1e-9) return 15;
  }
  // Donor fixture: isotropic subpixel motion in a widescreen world, and
  // independent axis scales for odd-sized drawables (no integer rounding).
  for(int h : {1080,1440,2160}) {
    const int w=h*16/9;
    if(!drawable_view(0,0,w,h,200.0*16/9,200,native)) return 238;
    const auto motion=native.project(8192,8192);
    const double expected=h/1600.0;
    if(std::abs(motion.x-expected)>1e-12 || std::abs(motion.y-expected)>1e-12) return 239;
    if(!drawable_view(8192,8192,w,h,200.0*16/9,200,native)) return 240;
    const auto stationary=native.project(8192,8192);
    const auto ground=native.project(0,0);
    if(stationary.x!=0 || stationary.y!=0 ||
       std::abs(ground.x+motion.x)>1e-12 || std::abs(ground.y+motion.y)>1e-12) return 241;
  }
  if(!drawable_view(-65536,65536,1001,701,320,200,native)) return 242;
  const auto half=native.project(-32768,98304);
  if(std::abs(half.x-1001.0/640)>1e-12 || std::abs(half.y-701.0/400)>1e-12) return 243;
  // Letterbox-excluded 4:3 rectangle, expanded world extent for zoom.
  if(!drawable_view(0,0,2880,2160,480,300,native)) return 16;
  const auto zoom=native.project(240LL*65536,150LL*65536);
  if(zoom.x!=1440 || zoom.y!=1080) return 17;
  if(drawable_view(0,0,0,2160,320,200,native) ||
     drawable_view(0,0,1920,1080,0,200,native) ||
     drawable_view(0,0,1920,1080,NAN,200,native)) return 18;
  // Invalid input must not overwrite the previously valid transform.
  if(native.project(240LL*65536,150LL*65536).x!=1440) return 19;
  // Quad placement preserves artwork extent independently of CPU scale.
  if(!drawable_view(65536,-65536,1920,1080,320,200,native)) return 20;
  DrawableQuad quad{};
  if(!project_quad(native,65536-8192,-65536+16384,2,5,false,quad)) return 21;
  if(quad.x!=-0.75 || std::abs(quad.y-1.35)>1e-9 ||
     quad.w!=12 || quad.h!=27) return 22;
  if(!project_quad(native,65536-8192,-65536+16384,2,5,true,quad)) return 23;
  if(quad.x!=-0.75 || std::abs(quad.y-28.35)>1e-9 ||
     quad.w!=12 || quad.h!=-27) return 24;
  if(project_quad(native,0,0,0,5,false,quad) ||
     project_quad(native,0,0,2,NAN,false,quad)) return 25;
  if(quad.h!=-27) return 26;
  const ViewTransform huge{INT64_MAX-1,INT64_MIN,65536,65536,0,0};
  if(!project_quad(huge,INT64_MAX,INT64_MIN+1,1,1,false,quad) ||
     quad.x!=1 || quad.y!=1 || quad.w!=65536 || quad.h!=65536) return 27;
  CopyBounds scissor{};
  if(!drawable_scissor(1920,1080,-0.75,1.35,11.25,28.35,scissor) ||
     scissor.x!=0 || scissor.y!=1052 || scissor.w!=11 || scissor.h!=27) return 28;
  CopyBounds left{},right{};
  if(!drawable_scissor(1920,1080,0,0,960.5,1080,left) ||
     !drawable_scissor(1920,1080,960.5,0,1920,1080,right) ||
     left.x+left.w!=right.x || left.w+right.w!=1920) return 29;
  if(!drawable_scissor(3840,2160,-1e300,-1e300,1e300,1e300,scissor) ||
     scissor.x||scissor.y||scissor.w!=3840||scissor.h!=2160) return 30;
  if(!drawable_scissor(1920,1080,2000,0,3000,10,scissor) || scissor.w!=0) return 31;
  if(drawable_scissor(1920,1080,3,0,2,1,scissor) ||
     drawable_scissor(1920,1080,0,NAN,1,1,scissor) ||
     drawable_scissor(0,1080,0,0,1,1,scissor)) return 32;
  if(scissor.w!=0 || scissor.x!=1920) return 33;
  // Exhaustively compare fractional clips to an independent pixel-center oracle.
  // Include empty, adjacent, partially visible and entirely offscreen intervals.
  for(int l=-8;l<=24;++l) for(int rr=l;rr<=24;++rr)
    for(int t=-4;t<=12;++t) for(int b=t;b<=12;++b) {
      const double x0=l/4.0,x1=rr/4.0,y0=t/4.0,y1=b/4.0;
      if(!drawable_scissor(4,3,x0,y0,x1,y1,scissor)) return 34;
      if(scissor.x<0 || scissor.y<0 || scissor.w<0 || scissor.h<0 ||
         scissor.x+scissor.w>4 || scissor.y+scissor.h>3) return 35;
      for(int y=0;y<3;++y) for(int x=0;x<4;++x) {
        const bool expected=x+0.5>=x0 && x+0.5<x1 &&
                            y+0.5>=y0 && y+0.5<y1;
        const int gy=2-y;
        const bool actual=x>=scissor.x && x<scissor.x+scissor.w &&
                          gy>=scissor.y && gy<scissor.y+scissor.h;
        if(actual!=expected) return 36;
      }
    }
  for(int k=1;k<=4;++k) {
    for(int i=-64;i<=64;++i) {
      double delta=i/16.0; int s=2*k;
      int rounded=-int(std::ceil(delta*s));
      if(std::abs(rounded+background_residual(delta,s,rounded,16)+delta*s)>1e-9) return 37;
    }
    if(background_residual(100,2*k,-32*k,16)!=0) return 38;
  }
  auto terrain_a=clip_copy({0,0,2,3,8,8},10,10);
  if(terrain_a.sx!=0||terrain_a.sy!=0||terrain_a.dx!=2||terrain_a.dy!=3||terrain_a.w!=8||terrain_a.h!=7) return 39;
  auto terrain_b=clip_copy({-2,1,1,-3,10,10},12,12);
  if(terrain_b.sx!=0||terrain_b.sy!=4||terrain_b.dx!=3||terrain_b.dy!=0||terrain_b.w!=8||terrain_b.h!=7) return 40;
  if(clip_copy({0,0,20,0,2,2},10,10).w) return 41;
  // Verify clipped copies against independent per-pixel source/destination bounds.
  for(int sx=-4;sx<=6;++sx) for(int sy=-4;sy<=6;++sy)
    for(int dx=-4;dx<=6;++dx) for(int dy=-4;dy<=6;++dy) {
      const auto clipped=clip_copy({sx,sy,dx,dy,4,3},5,5);
      if(clipped.w && (clipped.sx-sx!=clipped.dx-dx ||
                       clipped.sy-sy!=clipped.dy-dy)) return 42;
      for(int j=0;j<3;++j) for(int i=0;i<4;++i) {
        const bool expected=sx+i>=0 && sx+i<5 && sy+j>=0 && sy+j<5 &&
                            dx+i>=0 && dx+i<5 && dy+j>=0 && dy+j<5;
        const bool actual=clipped.w>0 && clipped.h>0 &&
                          sx+i>=clipped.sx && sx+i<clipped.sx+clipped.w &&
                          sy+j>=clipped.sy && sy+j<clipped.sy+clipped.h;
        if(expected!=actual) return 43;
      }
    }
  if(clip_copy({INT32_MIN,0,INT32_MAX,0,4,3},5,5).w) return 44;
  // HiDPI drawable, letterbox, widescreen and legacy scale independence.
  RenderViewport viewport{};
  for(int k : {1,2,3,4}) {
    if(!render_viewport(3840,2160,192,0,3456,2160,640*k,400*k,k,viewport)) return 45;
    if(viewport.world_w!=320 || viewport.world_h!=200 ||
       !viewport.transform(65536,-65536,native)) return 46;
    const auto corner=native.project(321LL*65536,199LL*65536);
    if(std::abs(corner.x-3456)>1e-9 || std::abs(corner.y-2160)>1e-9) return 47;
  }
  if(!render_viewport(2560,1440,0,0,2560,1440,800,400,1,viewport) ||
     viewport.world_w!=400 || viewport.world_h!=200) return 48;
  if(!render_viewport(1920,1080,240,0,1440,1080,640,400,1,viewport) ||
     !viewport.transform(0,0,native)) return 49;
  if(native.pixels_per_unit_x!=4.5 || native.pixels_per_unit_y!=5.4 ||
     native.origin_x!=0 || native.origin_y!=0) return 50;
  if(render_viewport(1920,1080,481,0,1440,1080,640,400,1,viewport) ||
     render_viewport(1920,1080,INT32_MAX,0,1440,1080,640,400,1,viewport) ||
     render_viewport(1920,1080,0,0,1440,1080,640,400,0,viewport) ||
     viewport.x!=240 || viewport.w!=1440) return 51;
  // Device-facing contract uses logical dimensions directly, independent
  // of low/high artwork and CPU scale. Preserve last valid layout on failure.
  if(!viewport_from_world(3840,2160,192,0,3456,2160,320,200,viewport) ||
     !viewport.transform(0,0,native) || viewport.world_w!=320 ||
     std::abs(native.project(320LL*65536,200LL*65536).x-3456)>1e-9) return 52;
  if(!viewport_from_world(2560,1440,0,0,2560,1440,400,200,viewport) ||
     viewport.world_w!=400 || viewport.world_h!=200) return 53;
  if(viewport_from_world(0,0,0,0,0,0,320,200,viewport) ||
     viewport_from_world(100,100,10,0,100,100,320,200,viewport) ||
     viewport.world_w!=400) return 54;
  // World-to-command geometry: anchor offsets in original hires texels.
  if(!viewport_from_world(1920,1080,0,0,1920,1080,320,200,viewport)) return 55;
  NativeSpriteGeometry sprite{};
  if(!native_sprite_geometry(viewport,65536+8192,65536,65536,65536,
      -1,2,4,6,0,0,320,200,sprite)) return 56;
  if(sprite.x16!=-147456 || sprite.y16!=353894 ||
     sprite.w!=12 || std::abs(sprite.h-16.2)>1e-9 ||
     sprite.clip.x||sprite.clip.y||sprite.clip.w!=1920||sprite.clip.h!=1080) return 57;
  NativeSpriteGeometry same{};
  if(!native_sprite_geometry(viewport,INT64_MAX,INT64_MIN+1,INT64_MAX-8192,INT64_MIN+1,
      -1,2,4,6,0,0,320,200,same) ||
      same.x16!=sprite.x16||same.y16!=sprite.y16) return 58;
  if(!native_sprite_geometry(viewport,0,0,0,0,0,0,4,6,0.25,1,2,3,same) ||
     same.clip.x!=1||same.clip.y!=5||same.clip.w!=11||same.clip.h!=11) return 59;
  std::int64_t fixed=123;
  if(physical_fixed16(140737488355328.0,fixed)||fixed!=123 ||
     !physical_fixed16(-140737488355328.0,fixed)||fixed!=INT64_MIN ||
     physical_fixed16(NAN,fixed)) return 60;
  if(native_sprite_geometry(viewport,0,0,0,0,0,0,0,6,0,0,320,200,same) ||
     same.clip.w!=11) return 61;
  // Compare native integer-scale traversal against the legacy ordered span
  // walker, for literal and fill runs, mirror and clipped roots.
  const unsigned char shadow[]={8,0,1,0,0,0,2,0,3,8,
                                7,0,1,0,0,0,254,255,9,255,255};
  for(int k=1;k<=4;++k) for(bool mirror : {false,true}) {
    std::vector<CopySpan> legacy,projected;
    if(!shcopy_spans(shadow,sizeof(shadow),2,2,3,4,k,mirror,
       24,24,4,5,15,15,-1,legacy) ||
       !native_shcopy_spans(shadow,sizeof(shadow),2,2,3,4,2*k,2*k,mirror,
       24,24,4,5,15,15,-1,0,projected)) return 62;
    // At scale 1 the legacy walker groups literal runs; the native
    // walker emits each texel separately. Compare ordered pixels instead
    // of the incidental span partition.
    auto flatten=[](const std::vector<CopySpan>& v) {
      std::vector<int> pixels;
      for(const auto& span:v) for(int i=0;i<span.count;++i)
        pixels.push_back(span.y*24+span.x+i);
      return pixels;
    };
    if(flatten(legacy)!=flatten(projected)) return 64;
  }
  std::vector<CopySpan> spans;
  if(!native_shcopy_spans(shadow,sizeof(shadow),2,2,2.25,3.25,5,3.5,false,
     16,16,0,0,16,16,-1,0,spans)) return 65;
  std::vector<int> coverage(256);
  for(const auto& span:spans) for(int i=0;i<span.count;++i)
    ++coverage[span.y*16+span.x+i];
  for(int y=0;y<16;++y) for(int x=0;x<16;++x)
    if(coverage[y*16+x]!=(x+0.5>=2.25&&x+0.5<7.25&&
                           y+0.5>=3.25&&y+0.5<6.75?1:0)) return 66;
  const auto count=spans.size();
  if(native_shcopy_spans(shadow,sizeof(shadow),2,2,2.25,3.25,5,3.5,false,
     16,16,0,0,16,16,-10,0,spans)||spans.size()!=count) return 67;
  {
  // Independent plane phases: integer raster + geometry residual reconstructs exact position.
  for (int k : {1,2,3,4}) for (double m : {0.0,0.25,0.5,1.0,1.5})
    for (int i=-65;i<=65;++i) {
      const double exact=ff_render::exact_plane_camera(i*4096,2*k,m);
      const int raster=int(std::ceil(exact));
      const auto phase=ff_render::from_raster(exact,raster);
      if(std::abs(raster+phase.sample_offset()-exact)>1e-12 ||
         phase.geometry_offset<0 || phase.geometry_offset>=1) return 117;
      const double delta=i/16.0;
      const int rounded=-int(std::ceil(delta*2*k));
      if(std::abs(rounded+ff_render::background_residual(delta,2*k,rounded,16)+delta*2*k)>1e-12) return 118;
    }
  if(ff_render::background_residual(100,2,-32,16)!=0) return 119;
  const auto clipped=ff_render::clip_copy({-2,1,1,-3,10,10},12,12);
  if(clipped.sx!=0||clipped.sy!=4||clipped.dx!=3||clipped.dy!=0||clipped.w!=8||clipped.h!=7) return 120;
  if(ff_render::clip_copy({0,0,20,0,2,2},10,10).w) return 121;
  // Different cloud velocities retain independent exact geometry.
  for(double velocity : {0.25,0.5,1.0,1.5}) {
    const double delta=0.375;
    const int rounded=-int(std::floor(6*velocity*delta+0.5));
    const auto residual=ff_render::parallax_residual(delta,6,velocity,rounded);
    if(std::abs(rounded+residual+6*velocity*delta)>1e-12) return 122;
    if(std::abs(double(ff_render::residual_fixed(residual))/65536-residual)>1.0/65536) return 123;
  }
  if(ff_render::wrap_visual_anchor(0,100,2,0,-0.25)!=100) return 124;
  if(ff_render::wrap_visual_anchor(100,100,2,0,-0.25)!=100) return 125;
  if(ff_render::wrap_visual_anchor(100,100,2,0,0.25)!=0) return 126;
  if(ff_render::wrap_visual_anchor(-200,100,2,0,0.25)!=0) return 127;
  using ff_render::picture_viewport;
  const auto hd=picture_viewport(640,400,1920,1080,false,true);
  if(hd.x!=96 || hd.y!=0 || hd.w!=1728 || hd.h!=1080 || hd.sharp!=3) return 128;
  const auto integer=picture_viewport(640,400,1920,1080,false,false);
  if(integer.x!=320 || integer.y!=140 || integer.w!=1280 || integer.h!=800 || integer.sharp) return 129;
  const auto stretch=picture_viewport(640,400,1920,1080,true,true);
  if(stretch.x!=240 || stretch.y!=0 || stretch.w!=1440 || stretch.h!=1080) return 130;
  if(picture_viewport(640,400,0,1080,false,true).valid()) return 131;
  const auto odd_view=picture_viewport(640,400,1001,701,false,true);
  if(odd_view.x!=0 || odd_view.y!=38 || odd_view.w!=1001 ||
     odd_view.h!=625 || odd_view.sharp!=2) return 132;
  // Same physical destination and world extent for either constructor,
  // independent of the legacy art-grid multiplier.
  for(bool stretch : {false,true}) for(bool fill : {false,true}) {
    const auto dst=picture_viewport(640,400,1001,701,stretch,fill);
    if(!ff_render::viewport_fits(dst,1001,701)) return 201;
    RenderViewport world{};
    if(!viewport_from_world(1001,701,dst.x,dst.y,dst.w,dst.h,320,200,world))
      return 202;
    for(int k : {1,2,3,4}) {
      RenderViewport art{};
      if(!render_viewport(1001,701,dst.x,dst.y,dst.w,dst.h,640*k,400*k,k,art))
        return 203;
      ViewTransform a{},b{};
      if(!art.transform(0,0,a)||!world.transform(0,0,b)||
         art.world_w!=world.world_w||art.world_h!=world.world_h||
         a.pixels_per_unit_x!=b.pixels_per_unit_x||
         a.pixels_per_unit_y!=b.pixels_per_unit_y||
         a.origin_x!=0||a.origin_y!=0) return 204;
    }
  }
  for(const auto bad : {ff_render::Viewport{0,0,0,1,0},
                        ff_render::Viewport{-1,0,1,1,0},
                        ff_render::Viewport{INT32_MAX,0,1,1,0},
                        ff_render::Viewport{0,1,1001,701,0}}) {
    if(ff_render::viewport_fits(bad,1001,701)) return 205;
    if(viewport_from_world(1001,701,bad.x,bad.y,bad.w,bad.h,320,200,viewport)||
       render_viewport(1001,701,bad.x,bad.y,bad.w,bad.h,640,400,1,viewport))
      return 206;
  }
  if(ff_render::viewport_fits(odd_view,0,701)||
     picture_viewport(640,400,1001,0,true,true).valid()) return 207;
  // Two adjoining source quads share exactly one projected boundary.
  const auto left=ff_render::project_quad(-32768,0,65536,65536,640,400,1728,1080);
  const auto right=ff_render::project_quad(32768,0,65536,65536,640,400,1728,1080);
  if(left.x+left.w!=right.x || left.x>=0 || left.w<=0) return 133;
  if(ff_render::project_edge(640LL*65536,640,1728)!=1728LL*65536) return 134;
  // Preserve the previous native gather-origin truncation, including
  // negative coordinates and fractional multipliers not representable in binary.
  for(int k : {1,2,3,4}) for(float m : {0.f,0.1f,0.25f,0.7f,1.f,1.5f})
    for(int i=-1025;i<=1025;++i) {
      const std::int64_t camera=std::int64_t(i)*4097;
      const int origin=int(std::floor(double(m)*camera/65536.0));
      const auto legacy=std::int64_t(k)*origin*65536-
          static_cast<std::int64_t>(k*double(m)*camera);
      if(ff_render::terrain_origin_fixed(camera,k,m,origin)!=legacy) return 138;
    }
  // Both namespace spellings must resolve to the same implementation.
  if(&ff_gpu::background_residual!=&ff_render::background_residual ||
     &ff_gpu::clip_copy!=&ff_render::clip_copy) return 139;
  // Shared projected edges must meet even at fractional scale, negative
  // origins and odd physical dimensions. Compare against rational arithmetic.
  for(int pw : {3,7,640}) for(int nw : {1,5,603,1728})
    for(int i=-32;i<=32;++i) {
      const int64_t x=int64_t(i)*4097,w=65536;
      const auto a=ff_render::project_quad(x,x,w,w,pw,pw,nw,nw);
      const auto b=ff_render::project_quad(x+w,x+w,w,w,pw,pw,nw,nw);
      if(a.x!=x*nw/pw || a.y!=x*nw/pw ||
         a.x+a.w!=b.x || a.y+a.h!=b.y ||
         b.x!=(x+w)*nw/pw || a.w<=0 || a.h<=0) return 140;
    }
  // Compare half-open fixed-point edges to an independent pixel-center count.
  for(int limit : {1,7,603}) for(int i=-3;i<=limit+3;++i)
    for(int delta : {-1,0,1}) {
      const int64_t e=int64_t(i)*65536+32768+delta;
      int expected=0;
      for(int x=0;x<limit;++x)
        if(int64_t(x)*65536+32768<e) ++expected;
      if(ff_render::fixed_pixel_edge(e,limit)!=expected ||
         ff_render::pixel_center_edge(double(e)/65536.0,limit)!=expected)
        return 141;
    }
  if(ff_render::fixed_pixel_edge(INT64_MIN,603)!=0 ||
     ff_render::fixed_pixel_edge(INT64_MAX,603)!=603 ||
     ff_render::fixed_pixel_edge(65536,0)!=0) return 142;
  // Adjacent fractional rectangles must partition the target at every
  // signed boundary, including exact half-pixel ties and one fixed unit
  // on either side. Both the fixed command and floating scissor agree.
  for(int limit : {1,7,603}) for(int i=-2;i<=limit+2;++i)
    for(int delta : {-1,0,1}) {
      const int64_t edge=int64_t(i)*65536+32768+delta;
      const double x=double(edge)/65536.0;
      const int expected=std::max(0,std::min(limit,i+(delta>0)));
      const double left=std::min(-3.0,x), right=std::max(double(limit)+3,x);
      CopyBounds a{},b{};
      if(!drawable_scissor(limit,1,left,0,x,1,a)||
         !drawable_scissor(limit,1,x,0,right,1,b)||
         a.x!=0||a.w!=expected||b.x!=expected||a.w+b.w!=limit||
         ff_render::fixed_pixel_edge(edge,limit)!=expected) return 208;
    }
  // Independent rational pixel-center oracle for signed translations.
  for(int pw=1;pw<=23;++pw) for(int nw=1;nw<=31;++nw)
    for(int delta=-pw;delta<=pw;++delta) {
      const int got=ff_render::project_translation(delta,pw,nw);
      const int64_t twice=int64_t(2)*delta*nw+pw;
      // The selected source index brackets the translated center.
      if(int64_t(2)*pw*got>twice ||
         int64_t(2)*pw*(got+1)<=twice) return 143;
    }
  if(ff_render::project_translation(-1,2,1)!=0 ||
     ff_render::project_translation(1,2,1)!=1) return 144;
  // Widescreen weather repeats only visual anchors, including multiple
  // periods, exact seam ties and fractional anchors.
  for(int ex : {0,80,320,640}) for(int x : {0,1,159,319}) {
    std::vector<int> actual,expected;
    ff_render::weather_repeats(x,320,-ex,320+ex,[&](double v){actual.push_back(int(v));});
    for(int p=-ex;p<320+ex;++p)
      if(((p%320)+320)%320==x) expected.push_back(p);
    if(actual!=expected) return 145;
  }
  std::vector<double> weather;
  ff_render::weather_repeats(319.5,320,-1,320,[&](double v){weather.push_back(v);});
  if(weather!=std::vector<double>{-0.5,319.5}) return 146;
  if(ff_render::weather_anchor(0,2,0.5,320)!=319 ||
     ff_render::weather_anchor(17,0,0.5,320)!=17 ||
     ff_render::weather_anchor(319,-2,0.5,320)!=0) return 147;
  // Donor boundary cases: more than one period and fraction clamping.
  if(ff_render::weather_anchor(1,642,0,320)!=319 ||
     ff_render::weather_anchor(10,3,-1,320)!=7 ||
     ff_render::weather_anchor(10,3,2,320)!=10) return 245;
  // Particle interpolation is continuous at wrapped seams; reset displacement
  // on respawn leaves the current anchor unchanged.
  for(int i=0;i<=16;++i) {
    const double alpha=i/16.0;
    const double x=ff_render::weather_anchor(1,4,alpha,320);
    const double unwrapped=1-(1-alpha)*4;
    if(x!=(unwrapped<0?unwrapped+320:unwrapped)) return 148;
    if(ff_render::weather_anchor(17,0,alpha,200)!=17) return 149;
  }
  // Latest CPU donor: retain fractional drawable edges through HiDPI conversion.
  const auto input=ff_render::stock_input_viewport({0,0,603,303,0},
      320,200,320,200,150,603,303,800,400);
  if(input.x!=133||input.y!=66||input.w!=533||input.h!=267) return 135;
  const auto odd_input=ff_render::stock_input_viewport({3,7,601,301,0},
      320,200,320,200,150,611,317,777,401);
  if(odd_input.x!=131||odd_input.y!=72||odd_input.w!=509||odd_input.h!=254) return 136;
  if(ff_render::stock_input_viewport({-1,0,603,303,0},
      320,200,320,200,150,603,303,800,400).valid()||
     ff_render::stock_input_viewport({1,0,603,303,0},
      320,200,320,200,150,603,303,800,400).valid()) return 137;
  }
  // The token allocator and scope validator share this art-grid extent.
  for(int bw : {320,321,426}) for(int k : {1,2,3,4})
    for(int percent=100;percent<=150;++percent) {
      const auto z=ff_render::zoom_extent(bw,200,percent);
      const auto p=ff_render::zoom_picture(z,bw*2*k,400*k);
      if(!p.valid()||p.width!=((bw*percent+50)/100)*2*k||
         p.height!=((200*percent+50)/100)*2*k||
         p.margin_x*2!=p.width-bw*2*k||p.margin_y*2!=p.height-400*k)
        return 218;
    }
  if(ff_render::zoom_picture(ff_render::zoom_extent(320,200,150),641,400).valid()||
     ff_render::zoom_picture(ff_render::zoom_extent(320,200,150),640,800).valid()||
     ff_render::zoom_picture(ff_render::zoom_extent(320,200,150),320*100,200*100).valid())
    return 219;
  // Centered zoom preserves the stock camera and physical target, including
  // odd expanded extents and widescreen. Independent rational edge oracle.
  for(int bw : {320,321,400}) for(int percent=100;percent<=150;++percent) {
    RenderViewport base{};
    if(!viewport_from_world(1920,1080,96,0,1728,1080,bw,200,base)) return 150;
    const int ew=(bw*percent+50)/100,eh=(200*percent+50)/100;
    const int64_t cx=-1234567,cy=987654;
    ViewTransform zoomed{};
    if(!centered_world_transform(base,percent,cx,cy,zoomed)) return 151;
    const auto center=zoomed.project(cx+int64_t(bw)*32768,cy+200LL*32768);
    const auto first=zoomed.project(cx-int64_t(ew-bw)*32768,cy-int64_t(eh-200)*32768);
    const auto last=zoomed.project(cx+int64_t(ew+bw)*32768,cy+int64_t(eh+200)*32768);
    if(std::abs(center.x-864)>1e-9||std::abs(center.y-540)>1e-9||
       std::abs(first.x)>1e-9||std::abs(first.y)>1e-9||
       std::abs(last.x-1728)>1e-9||std::abs(last.y-1080)>1e-9||
       base.world_w!=bw||base.world_h!=200||zoomed.camera_x!=cx||zoomed.camera_y!=cy)
      return 152;
    if(percent==100) {
      ViewTransform stock{};
      if(!base.transform(cx,cy,stock)||stock.origin_x!=zoomed.origin_x||
         stock.origin_y!=zoomed.origin_y||stock.pixels_per_unit_x!=zoomed.pixels_per_unit_x||
         stock.pixels_per_unit_y!=zoomed.pixels_per_unit_y) return 153;
    }
  }
  {
    RenderViewport invalid{};
    ViewTransform keep{1,2,3,4,5,6};
    if(centered_world_transform(invalid,150,0,0,keep)||keep.origin_x!=5) return 154;
  }
  // Dynamic sprite culling uses the expanded picture, not the stock
  // simulation rectangle. Exercise all four margins and fractional edges.
  {
    constexpr int64_t u=65536;
    for(int percent=100;percent<=150;++percent) {
      const auto z=ff_render::zoom_extent(320,200,percent);
      const int w=z.width*2,h=z.height*2;
      const int64_t mx=int64_t(w-640)*u/2,my=int64_t(h-400)*u/2;
      const int64_t xs[]={-mx-4*u,-mx-4*u+1,-mx,0,640*u,640*u+mx-1,640*u+mx};
      const int64_t ys[]={-my-6*u,-my-6*u+1,-my,0,400*u,400*u+my-1,400*u+my};
      for(auto x:xs) for(auto y:ys) {
        const bool expected=x+4*u>-mx && y+6*u>-my &&
          x<640*u+mx && y<400*u+my;
        if(sprite_intersects_picture(x+mx,y+my,4,6,w,h)!=expected) return 155;
      }
    }
    if(sprite_intersects_picture(INT64_MIN,0,4,6,960,600)||
       sprite_intersects_picture(INT64_MAX,0,4,6,960,600)||
       sprite_intersects_picture(0,0,0,6,960,600)||
       !sprite_intersects_picture(-4*u+1,-6*u+1,4,6,960,600)) return 156;
  }
  // Independent per-pixel oracle: periodic terrain copies cover each
  // point exactly once, including negative offsets and many repeats.
  for(int period : {1,3,17,64}) for(int extent : {1,33,200,481})
    for(int offset=-2*period-1;offset<=2*period+1;++offset) {
      std::vector<int> counts(extent);
      ff_render::background_repeats(offset,period,extent,[&](int v) {
        for(int p=0;p<extent;++p)
          if(p+v>=0 && p+v<period) ++counts[p];
      });
      for(int count:counts) if(count!=1) return 157;
    }
  int emitted=0;
  ff_render::background_repeats(0,0,100,[&](int){++emitted;});
  ff_render::background_repeats(0,10,0,[&](int){++emitted;});
  if(emitted) return 158;
  // Fixed-point weather dots straddling a seam retain precisely one phase.
  for(int scale : {2,4,6,8}) for(int period : {200,320})
    for(int margin : {0,1,53,80,240}) for(double anchor :
      {-0.25,0.0,0.25,double(period)-0.25,double(period)-0.00000001,double(period)}) {
      const int64_t unit=int64_t(scale)*65536,span=period*unit;
      const int64_t a=ff_render::residual_fixed(anchor*scale);
      const int64_t lo=-margin*unit,hi=(period+margin)*unit;
      std::vector<int64_t> actual,expected;
      ff_render::weather_dot_repeats(anchor,period,margin,scale,
        [&](int64_t v){actual.push_back(v);});
      for(int k=-5;k<=5;++k) {
        const auto v=a+k*span;
        if(v<hi && v+unit>lo) expected.push_back(v);
      }
      if(actual!=expected) return 220;
    }
  // Expanded weather copies retain the stock torus and include fractional
  // anchors crossing either seam. Check against an independent lattice.
  for(int percent=100;percent<=150;++percent) {
    const auto z=ff_render::zoom_extent(320,200,percent);
    const int ex=z.gatherExtraX(),ey=z.gatherExtraY();
    for(double x : {0.0,0.25,319.75}) for(double y : {0.0,0.5,199.75}) {
      std::vector<double> xs,ys,expected_x,expected_y;
      ff_render::weather_repeats(x,320,-ex-1,320+ex,[&](double p){xs.push_back(p);});
      ff_render::weather_repeats(y,200,-ey-1,200+ey,[&](double p){ys.push_back(p);});
      for(int k=-3;k<=3;++k) {
        const double px=x+k*320,py=y+k*200;
        if(px>=-ex-1 && px<320+ex) expected_x.push_back(px);
        if(py>=-ey-1 && py<200+ey) expected_y.push_back(py);
      }
      if(xs!=expected_x || ys!=expected_y) return 159;
    }
  }
  // Snow uses the same periodic emitter as rain. Interpolate the actual
  // signed displacement across seams, but never interpolate a respawn.
  for(int period : {200,320}) for(int current : {0,1,period-2,period-1})
    for(int delta : {-7,-1,0,1,7}) for(int eighth=0;eighth<=8;++eighth) {
      const double alpha=eighth/8.0;
      const double anchor=ff_render::weather_anchor(current,delta,alpha,period);
      int expected8=(8*current-(8-eighth)*delta)%(8*period);
      if(expected8<0) expected8+=8*period;
      if(anchor!=expected8/8.0) return 221;
      for(int margin : {0,1,80}) {
        std::vector<int64_t> actual,expected;
        const int64_t unit=4LL*65536;
        ff_render::weather_dot_repeats(anchor,period,margin,4,
          [&](int64_t v){actual.push_back(v);});
        for(int k=-3;k<=3;++k) {
          const int64_t v=expected8*(unit/8)+k*period*unit;
          if(v<(period+margin)*unit && v+unit>-margin*unit) expected.push_back(v);
        }
        if(actual!=expected) return 222;
      }
    }
  // Donor's explicit legacy dither pattern, independent of partition coverage.
  const int night_columns[]={0,1,2,3,4,3,2,1,2,3,4,3,2};
  for(int i=0;i<13;++i) if(ff_render::night_edge_column(i)!=night_columns[i]) return 244;
  // Night mask partition: every destination pixel is covered once,
  // the central mask is unchanged and all reflected samples stay in bounds.
  for(int wide : {0,53,80}) for(int zoom=100;zoom<=150;++zoom)
    for(int block : {2,4,6,8}) {
    const auto z=ff_render::zoom_extent(320+2*wide,200,zoom);
    for(int stock : {320*block,200*block}) {
      const int extent=(stock==320*block?z.width:z.height)*block;
      const int start=(extent-stock)/2;
      std::vector<int> samples(extent,-1);
      bool valid=true;
      ff_render::night_axis_clips(extent,stock,start,block,[&](int dst,int src,int len) {
        if(dst<0||src<0||len<=0||dst+len>extent||src+len>stock) {valid=false;return;}
        for(int p=0;p<len;++p) {
          if(samples[dst+p]!=-1) valid=false;
          samples[dst+p]=src+p;
        }
      });
      if(!valid) return 160;
      for(int p=0;p<extent;++p) {
        if(samples[p]<0) return 161;
        if(p>=start && p<start+stock && samples[p]!=p-start) return 162;
        // Independent legacy reflection oracle, including partial blocks.
        const int distance=p<start?start-1-p:p-start-stock;
        if(distance>=0 && (p<start || p>=start+stock)) {
          const int d=distance/block;
          const int j=d==0?0:1+std::min((d-1)%6,6-(d-1)%6);
          const int source=p<start?(j+1)*block-1-distance%block:
            stock-(j+1)*block+distance%block;
          if(samples[p]!=source) return 163;
        }
      }
    }
  }
  // Composed-frame input keeps the wire rectangle 320x200 and switches
  // only for submitted native aiming frames, including high-DPI/wide output.
  for(int percent=100;percent<=150;++percent) {
    for(bool native : {false,true}) for(bool aiming : {false,true}) {
      const int effective=ff_render::input_zoom_percent(native,aiming,percent);
      if(effective!=(native&&aiming?percent:100)) return 165;
      const auto z=ff_render::zoom_extent(426,200,effective);
      const auto rect=ff_render::stock_input_viewport({20,40,1704,800,0},
        426,200,320,200,effective,1800,900,900,450);
      if(!rect.valid()) return 166;
      const int l=int((20+1704.0*(z.width-320)/(2*z.width))/2);
      const int r=int((20+1704.0*(z.width+320)/(2*z.width))/2);
      const int top=int((40+800.0*(z.height-200)/(2*z.height))/2);
      const int bottom=int((40+800.0*(z.height+200)/(2*z.height))/2);
      if(rect.x!=l||rect.y!=top||rect.w!=r-l||rect.h!=bottom-top) return 167;
    }
  }
  // Programmatic pointer warps must invert the composed viewport mapping,
  // including fractional HiDPI edges, letterbox and resized windows.
  for(int percent=100;percent<=150;++percent) for(int dpi : {1,2,3})
    for(int width : {800,901,1280}) {
      const auto rect=ff_render::stock_input_viewport(
        {13*dpi,17*dpi,(width-26)*dpi,480*dpi,0},
        426,200,320,200,percent,width*dpi,520*dpi,width,520);
      if(!rect.valid()) return 223;
      for(int axis=0;axis<2;++axis) {
        const int lo=axis?rect.y:rect.x,hi=lo+(axis?rect.h:rect.w);
        const int extent=axis?200:320;
        for(int cell=-1;cell<=extent;++cell) {
          const int point=ff_input::window_pointer(cell,lo,hi,extent);
          if(point<lo||point>=hi) return 224;
          const int expected=std::max(0,std::min(cell,extent-1));
          const int actual=ff_input::logical_pointer(point,lo,hi,extent);
          if(actual!=expected) return 225;
        }
      }
    }
  for(int value=-100;value<=1100;++value) {
    const int p=ff_input::remap_pointer(value,0,1000,167,833);
    if(p<167||p>=833) return 168;
    const int before=ff_input::logical_pointer(value,0,1000,320);
    const int after=ff_input::logical_pointer(p,167,833,320);
    if(after<0||after>=320||std::abs(before-after)>1) return 169;
    const int restored=ff_input::remap_pointer(p,167,833,0,1000);
    if(std::abs(ff_input::logical_pointer(restored,0,1000,320)-before)>1) return 170;
  }
  if(ff_input::logical_pointer(999,0,1000,200)!=199||
     ff_input::logical_pointer(-1,0,1000,200)!=0||
     ff_input::logical_pointer(2,0,0,200)!=0) return 171;
  // Forecast eligibility is fail-closed, and the endpoint cannot exceed one tick.
  for(unsigned mask=0;mask<2048;++mask) {
    ff_render::PredictionEligibility p;
    p.requested=mask&1; p.timed=mask&2; p.consecutive=mask&4;
    p.local_ship=mask&8; p.focused=mask&16; p.supported_motion=mask&32;
    p.demo=mask&64; p.network=mask&128; p.paused=mask&256; p.menu=mask&512; p.transitioning=mask&1024;
    p.tick_duration=0.033; p.elapsed=0.0165;
    if(ff_render::prediction_allowed(p)!=(mask==63)) return 226;
  }
  ff_render::PredictionEligibility policy;
  policy.requested=policy.timed=policy.consecutive=policy.local_ship=
    policy.focused=policy.supported_motion=true;
  policy.tick_duration=0.033;
  for(double elapsed : {-0.001,0.0,0.0165,0.033,0.034}) {
    policy.elapsed=elapsed;
    if(ff_render::prediction_allowed(policy)!=(elapsed>=0 && elapsed<=0.033)) return 227;
    const auto f=ff_render::prediction_fraction(elapsed,policy.tick_duration);
    const auto x=ff_render::prediction_position(-65536,65536,f);
    if(f<0||f>1||x<-65536||x>65536) return 228;
    if(elapsed==0.0165 && x!=0) return 229;
  }
  // Invalid timing must never turn an otherwise eligible frame into a forecast.
  const double nan=std::numeric_limits<double>::quiet_NaN();
  const double inf=std::numeric_limits<double>::infinity();
  for(double duration : {nan,inf,-inf,-0.033,0.0,0.033})
    for(double elapsed : {nan,inf,-inf,-0.001,0.0,0.0165,0.033,0.034}) {
      policy.tick_duration=duration;
      policy.elapsed=elapsed;
      const bool expected=duration==0.033 && (elapsed==0.0 || elapsed==0.0165 || elapsed==0.033);
      if(ff_render::prediction_allowed(policy)!=expected) {
        std::cerr << "prediction eligibility duration=" << duration << " elapsed=" << elapsed << '\n';
        return 226;
      }
    }
  // One representable step outside either endpoint must disable prediction.
  // The interpolation helper itself clamps to the confirmed/forecast endpoints.
  policy.tick_duration=0.033;
  const double before_zero=std::nextafter(0.0,-inf);
  const double after_tick=std::nextafter(policy.tick_duration,inf);
  for(double elapsed : {before_zero,0.0,std::nextafter(0.0,inf),
                        std::nextafter(policy.tick_duration,0.0),
                        policy.tick_duration,after_tick}) {
    policy.elapsed=elapsed;
    const bool expected=elapsed>=0 && elapsed<=policy.tick_duration;
    if(ff_render::prediction_allowed(policy)!=expected) return 227;
    const auto fraction=ff_render::prediction_fraction(elapsed,policy.tick_duration);
    const auto exact=elapsed<=0 ? 0.0 : elapsed>=policy.tick_duration ? 1.0 : elapsed/policy.tick_duration;
    if(fraction!=exact) return 228;
  }
  for(double elapsed : {nan,inf,-inf})
    if(ff_render::prediction_fraction(elapsed,0.033)!=0 ||
       ff_render::prediction_fraction(0.01,elapsed)!=0) return 230;
  policy.tick_duration=0;
  if(ff_render::prediction_allowed(policy)||ff_render::prediction_fraction(1,0)!=0) return 230;
  if(ff_render::prediction_fraction(0.25,1)!=0.25 ||
     ff_render::prediction_position(-65536,65536,0.25)!=-32768 ||
     ff_render::prediction_position(65536,-65536,0.25)!=32768 ||
     ff_render::prediction_position(10,20,-1)!=10 ||
     ff_render::prediction_position(10,20,2)!=20) return 246;
  // Common motion and changing look-ahead share the same fixed-point phase.
  for(std::int64_t ship : {-1000001LL,0LL,1000001LL})
    for(std::int64_t offset : {-655361LL,0LL,655361LL})
      for(std::int64_t step : {-131073LL,-1LL,0LL,1LL,131073LL})
        for(std::int64_t drift : {-65537LL,-1LL,0LL,1LL,65537LL})
          for(int sample=0;sample<=16;++sample) {
            const double f=sample/16.0;
            const auto ship_endpoint=ff_render::linear_prediction_endpoint(ship-step,ship);
            const auto camera_endpoint=ff_render::linear_prediction_endpoint(
              ship-offset-step+drift,ship-offset);
            const auto v=ff_render::prediction_axis(ship,ship-offset,ship_endpoint,camera_endpoint,f);
            const auto expected=offset+static_cast<std::int64_t>(drift*f);
            if(v.ship-v.camera!=expected || v.ship!=ship+static_cast<std::int64_t>(step*f)) return 231;
            for(int scale : {1,2,4,8}) {
              if(ff_render::object_origin_fixed(v.ship,v.camera,scale,3,-2)!=scale*(expected-5*65536)) return 232;
            }
          }
  // Shortest heading arc, including wrap, half-turn ties and legacy phase rounding.
  for(int from=0;from<256;++from) for(int to=0;to<256;++to) {
    int delta=to-from;
    if(delta>128) delta-=256;
    if(delta<-128) delta+=256;
    for(int sample=0;sample<=8;++sample) {
      const auto a=ff_render::prediction_heading(from,to,256,sample/8.0);
      if(a!=(from+delta*sample/8+256)%256) return 233;
      for(int dirs : {8,16,32,64})
        if(ff_render::prediction_sprite_phase(a,3,dirs,256)!=3+((a+128/dirs)%256)*dirs/256) return 234;
    }
  }
  // Unsupported/unknown devices and input suppression must fall back.
  for(int device=-2;device<=4;++device)
    for(bool ignored : {false,true}) for(bool message : {false,true}) {
      ff_render::PredictionEligibility p;
      p.requested=p.timed=p.consecutive=p.local_ship=p.focused=true;
      p.tick_duration=0.033; p.elapsed=0.01;
      p.supported_motion=ff_render::prediction_input_supported(device,ignored,message);
      if(ff_render::prediction_allowed(p)!=((device==0||device==1)&&!ignored&&!message)) return 235;
    }
  // Match primary aliases and exact parallel bindings to the tick protocol.
  for(unsigned low=1;low<128;++low)
    for(unsigned extended=0;extended<2;++extended)
      for(unsigned scan=0;scan<256;++scan)
        for(unsigned aliases=0;aliases<2;++aliases) {
          const unsigned raw=low|(extended?0xe000:0);
          const bool expected=scan!=0 && (scan%128)==low && (aliases || (scan/128)==extended);
          if(ff_input::live_scan_matches(raw,scan,aliases)!=expected) return 236;
        }
  for(unsigned scan=0;scan<256;++scan)
    if(ff_input::live_scan_matches(0,scan,true)||ff_input::live_scan_matches(0,scan,false)) return 237;
  return 0;
}
