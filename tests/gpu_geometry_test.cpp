#include "1sp_gpu_geometry.h"
#include "1sp_visual_phase.h"
#include "1sp_viewport.h"
#include <cmath>
#include <iostream>
#include <initializer_list>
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
  if(frac.x || frac.y || frac.w!=100 || frac.h!=80) return 12;
  // Quarter of one original hires texel = 1/8 world unit.
  for (int h : {1080,1440,2160}) {
    const int w=h*16/9;
    const auto native=drawable_view(0,0,w,h,200.0*16/9,200);
    const auto p=native.project(8192,8192);
    const double expected=h/1600.0;
    if(std::abs(p.x-expected)>1e-12 || std::abs(p.y-expected)>1e-12) return 13;
    const auto camera=drawable_view(8192,8192,w,h,200.0*16/9,200);
    const auto stationary=camera.project(8192,8192);
    if(stationary.x!=0 || stationary.y!=0) return 14;
    const auto ground=camera.project(0,0);
    if(std::abs(ground.x+p.x)>1e-12 || std::abs(ground.y+p.y)>1e-12) return 15;
  }
  const auto odd=drawable_view(-65536,65536,1001,701,320,200);
  const auto half=odd.project(-32768,98304);
  if(std::abs(half.x-1001.0/640)>1e-12 || std::abs(half.y-701.0/400)>1e-12) return 16;
  // Independent plane phases: integer raster + geometry residual reconstructs exact position.
  for (int k : {1,2,3,4}) for (double m : {0.0,0.25,0.5,1.0,1.5})
    for (int i=-65;i<=65;++i) {
      const double exact=ff_render::exact_plane_camera(i*4096,2*k,m);
      const int raster=int(std::ceil(exact));
      const auto phase=ff_render::from_raster(exact,raster);
      if(std::abs(raster+phase.sample_offset()-exact)>1e-12 ||
         phase.geometry_offset<0 || phase.geometry_offset>=1) return 17;
      const double delta=i/16.0;
      const int rounded=-int(std::ceil(delta*2*k));
      if(std::abs(rounded+ff_render::background_residual(delta,2*k,rounded,16)+delta*2*k)>1e-12) return 18;
    }
  if(ff_render::background_residual(100,2,-32,16)!=0) return 19;
  const auto clipped=ff_render::clip_copy({-2,1,1,-3,10,10},12,12);
  if(clipped.sx!=0||clipped.sy!=4||clipped.dx!=3||clipped.dy!=0||clipped.w!=8||clipped.h!=7) return 20;
  if(ff_render::clip_copy({0,0,20,0,2,2},10,10).w) return 21;
  // Different cloud velocities retain independent exact geometry.
  for(double velocity : {0.25,0.5,1.0,1.5}) {
    const double delta=0.375;
    const int rounded=-int(std::floor(6*velocity*delta+0.5));
    const auto residual=ff_render::parallax_residual(delta,6,velocity,rounded);
    if(std::abs(rounded+residual+6*velocity*delta)>1e-12) return 22;
    if(std::abs(double(ff_render::residual_fixed(residual))/65536-residual)>1.0/65536) return 23;
  }
  if(ff_render::wrap_visual_anchor(0,100,2,0,-0.25)!=100) return 24;
  if(ff_render::wrap_visual_anchor(100,100,2,0,-0.25)!=100) return 25;
  if(ff_render::wrap_visual_anchor(100,100,2,0,0.25)!=0) return 26;
  if(ff_render::wrap_visual_anchor(-200,100,2,0,0.25)!=0) return 27;
  using ff_render::picture_viewport;
  const auto hd=picture_viewport(640,400,1920,1080,false,true);
  if(hd.x!=96 || hd.y!=0 || hd.w!=1728 || hd.h!=1080 || hd.sharp!=3) return 28;
  const auto integer=picture_viewport(640,400,1920,1080,false,false);
  if(integer.x!=320 || integer.y!=140 || integer.w!=1280 || integer.h!=800 || integer.sharp) return 29;
  const auto stretch=picture_viewport(640,400,1920,1080,true,true);
  if(stretch.x!=240 || stretch.y!=0 || stretch.w!=1440 || stretch.h!=1080) return 30;
  if(picture_viewport(640,400,0,1080,false,true).valid()) return 31;
  const auto odd_view=picture_viewport(640,400,1001,701,false,true);
  if(!odd_view.valid() || odd_view.w>1001 || odd_view.h>701) return 32;
  // Two adjoining source quads share exactly one projected boundary.
  const auto left=ff_render::project_quad(-32768,0,65536,65536,640,400,1728,1080);
  const auto right=ff_render::project_quad(32768,0,65536,65536,640,400,1728,1080);
  if(left.x+left.w!=right.x || left.x>=0 || left.w<=0) return 33;
  if(ff_render::project_edge(640LL*65536,640,1728)!=1728LL*65536) return 34;
  return 0;
}
