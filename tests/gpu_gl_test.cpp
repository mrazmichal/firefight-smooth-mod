#include <cstdio>
// Strict GL/GLES integration test: no CPU fallback and no game assets required.
#include "1sp_gl.h"
#include "1sp_gpu_backend.h"
#include "1sp_gpu_cache.h"
#include "1sp_gpu_geometry.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <iostream>
#include <vector>
#include <cstring>
#include <string>
#include <cctype>
#include <cstdint>
#include <algorithm>
#include <cmath>

// Same ABI as the legacy walker, linked from cwengine (not a reimplementation).
struct RLE {
  int x,y,sx,sy,mirror,eos;
  unsigned char* def;
  int scr_sx,scr_sy,scr_llen;
  unsigned char* scr_adr;
};
extern "C" { extern RLE rle; extern unsigned char* cc_result; }
// The standalone walker test links the engine logger, not game/main.cpp.
// Provide the same static data symbol without pulling in legacy headers.
// Defined in a separate translation unit with the actual Comm declaration.
extern "C" void _uniput(int,intptr_t);
extern "C" void _uniput_scaled(int,intptr_t,int,int);

#ifndef APIENTRY
#define APIENTRY
#endif

// Exercise actual GL texture deletion/recreation while earlier draws are
// already submitted. A two-pixel budget forces eviction on every miss.
static int cache_eviction_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(5,1,5,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),99);
  ff_gpu::SpriteCache cache(4,vd_gl_sprite_create,vd_gl_sprite_free,true);
  unsigned char data[]={7,0,1,0,0,0,1,0,0,255,255};
  const unsigned char expected[]={7,0,23,7,0};
  const std::uint64_t ids[]={1,2,3,1,2};
  const auto transfers=vd_gl_frame_transfers();
  for(int i=0;i<5;++i) {
    data[8]=expected[i];
    const auto tex=cache.get(ids[i],1,data,sizeof(data),1,1);
    if(!tex || cache.bytes()>4 || !vd_gl_scene_sprite(tex,float(i),0,1,1)) return 90;
  }
  // Delete remaining names before readback; prior draws must still be valid.
  cache.clear();
  const auto after=vd_gl_frame_transfers();
  if(cache.bytes() || after.legacy_uploads!=transfers.legacy_uploads ||
     after.scene_readbacks!=transfers.scene_readbacks) return 91;
  const auto actual=backend.capture();
  if(actual.size()!=sizeof(expected) ||
     !std::equal(actual.begin(),actual.end(),expected)) return 92;
  backend.end();
  return 0;
}

// R5 scene-target oracle: actual indexed rasterization, no enlarged legacy
// buffer. Readback normalizes desktop GL and GLES integer formats.


static int scene_target_commands()
{
  const unsigned char art[]={0,1,7,1,0,0,9,1};
  const auto sprite=vd_gl_sprite_create(2,2,art);
  if(!sprite) return 93;
  for(int nh : {1080,1440,2160}) {
    const int nw=nh*16/9;
    if(!vd_gl_scene_resize(nw,nh)) return 94;
    std::vector<unsigned char> last;
    for(int frame=0;frame<4;++frame) {
      const std::int64_t cam=frame==3?65536:0;
      ff_gpu::ViewTransform view{};
      if(!ff_gpu::drawable_view(cam,cam,nw,nh,200.0*nw/nh,200,view)) return 95;
      view.origin_x=16.17; view.origin_y=12.17;
      ff_gpu::DrawableQuad q{};
      if(!ff_gpu::project_quad(view,cam+(frame?8192:0),cam,1,1,false,q)) return 96;
      if(!vd_gl_scene_begin(11) ||
         !vd_gl_scene_sprite(sprite,float(q.x),float(q.y),float(q.w),float(q.h))) return 97;
      std::vector<unsigned char> raw(std::size_t(nw)*nh);
      if(!vd_gl_scene_read_indices(raw.data(),raw.size())) return 98;
      vd_gl_scene_end();
      for(int y=0;y<nh;++y) for(int x=0;x<nw;++x) {
        const double sx=(x+0.5-q.x)*2/q.w, sy=(y+0.5-q.y)*2/q.h;
        unsigned expected=11;
        if(sx>=0 && sx<2 && sy>=0 && sy<2) {
          if(sy<1) expected=sx<1?0:7;
          else if(sx>=1) expected=9;
        }
        if(raw[std::size_t(y)*nw+x]!=expected) {
          std::cerr<<"scene mismatch "<<nw<<"x"<<nh<<" frame "<<frame<<" at "<<x<<","<<y<<"\n";
          return 99;
        }
      }
      if((frame==1 && raw==last) || (frame>=2 && raw!=last)) return 100;
      last.swap(raw);
    }
  }
  vd_gl_sprite_free(sprite);
  return 0;
}

// Exercise fractional geometry through the canonical command stream,
// rather than the low-level GL sprite primitive.
static int scene_sprite_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(19,13,19,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  Command c(Operation::sprite,SurfaceView(gpu));
  c.asset=0x6ffff000; c.revision=1; c.artworkType=0x100;
  c.rows=2; c.scale=3; c.area={0,0,6,6};
  c.definition={8,0,1,0,0,0,2,0,0,7,7,0,1,0,1,0,1,0,9,255,255};
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(19,13,0,0,19,13,19,13,viewport)) return 112;
  // Project from actual world/camera coordinates, including fractional
  // displacement and the original artwork anchor, before command conversion.
  // A 2x2 texel sprite spans one world unit at hires.
  viewport.world_w=19.0/7; viewport.world_h=13.0/5;
  ff_gpu::SceneSpriteGeometry g{};
  // Choose exact binary world coordinates and compare to an independent
  // pixel-center oracle using the resulting drawable origin (1.3125,2.1875).
  if(!ff_gpu::scene_sprite_geometry(viewport,65536+12288,65536+28672,
       65536,65536,0,0,2,2,2.0/7,3.0/5,8.0/7,8.0/5,g)) return 115;
  if(g.x16!=86016 || g.y16!=143360 ||
     std::abs(g.w-7)>1e-9 || std::abs(g.h-5)>1e-9 ||
     g.clip.x!=2||g.clip.y!=3||g.clip.w!=6||g.clip.h!=5) return 116;
  auto rejected=c;
  rejected.mode=4;
  if(apply_scene_sprite_geometry(rejected,viewport,g) ||
     rejected.coordinates!=Coordinates::legacy) return 113;
  if(!apply_scene_sprite_geometry(c,viewport,g) || c.area.w!=6 || c.area.h!=6 ||
     c.scale!=3 || c.rows!=2 || apply_scene_sprite_geometry(c,viewport,g)) return 114;
  c.mirror=2;
  backend.execute(c);
  const auto raw=backend.capture();
  for(int y=0;y<13;++y) for(int x=0;x<19;++x) {
    const double sx=(x+0.5-1.3125)*2/7,sy=(7.1875-y-0.5)*2/5;
    unsigned expected=11;
    if(x>=2 && x<8 && y>=3 && y<8 && sx>=0 && sx<2 && sy>=0 && sy<2) {
      // sy is already reversed by the mirrored quad: row zero has
      // two literal texels (0,7), row one has only the right texel (9).
      if(sy<1) expected=sx<1?0:7;
      else if(sx>=1) expected=9;
    }
    if(raw[size_t(y)*19+x]!=expected) return 109;
  }
  c.mode=4;
  try { backend.execute(c); return 110; } catch(const std::logic_error&) {}
  if(gpu->valid()) return 111;
  vd_gl_asset_invalidate(c.asset,6);
  return 0;
}

// Scene rectangle coverage shares pixel-center rules with sprite clips.
// Exercise the fractional scratch optimization with real dependent LUT
// draws. A patterned scene makes stale scratch texels visible, and the
// noncommutative modes must observe the preceding draw in submission order.
static int scene_fractional_effect_commands()
{
  using namespace ff_render;
  constexpr int w=19,h=13;
  auto storage=std::make_shared<SurfaceStorage>(w,h,w,Role::gpu);
  const SurfaceView root(storage);
  GpuBackend backend;
  backend.begin(root,0);
  std::vector<unsigned char> expected(w*h);
  for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
    Command seed(Operation::rectangle,root);
    seed.area={x,y,1,1}; seed.color=static_cast<unsigned char>((x*13+y*29)&255);
    backend.execute(seed); expected[y*w+x]=seed.color;
  }
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(w,h,0,0,w,h,w,h,viewport)) return 180;
  for(int pass=0;pass<6;++pass) {
    Command c(Operation::sprite,root);
    c.asset=0x6ffff300; c.revision=1; c.artworkType=0x100;
    c.rows=2; c.scale=1; c.area={0,0,2,2};
    c.definition={8,0,1,0,0,0,2,0,0,7,7,0,1,0,1,0,1,0,9,255,255};
    c.mode=pass%3==0?3:pass%3==1?5:6;
    c.mirror=pass%2?2:0;
    c.lut.resize(c.mode==3?256:65536);
    for(size_t i=0;i<c.lut.size();++i)
      c.lut[i]=static_cast<unsigned char>((3*(i/256)+5*(i%256)+17)&255);
    const double x=pass<3?-0.3125:12.1875;
    const double y=pass%2?8.3125:1.1875;
    const double qw=7.0,qh=5.0;
    ff_gpu::SceneSpriteGeometry g{};
    if(!ff_gpu::drawable_fixed16(x,g.x16)||!ff_gpu::drawable_fixed16(y,g.y16)) return 181;
    g.w=qw; g.h=qh; g.clip={1,1,w-2,h-2};
    if(!apply_scene_sprite_geometry(c,viewport,g)) return 182;
    backend.execute(c);
    for(int py=1;py<h-1;++py) for(int px=1;px<w-1;++px) {
      const double sx=(px+0.5-x)*2/qw;
      const double sy=(c.mirror?y+qh-py-0.5:py+0.5-y)*2/qh;
      if(sx<0||sx>=2||sy<0||sy>=2) continue;
      if(sy>=1&&sx<1) continue;
      const unsigned src=sy<1?(sx<1?0:7):9;
      auto& dst=expected[py*w+px];
      const unsigned index=c.mode==3?dst:c.mode==5?src*256+dst:dst*256+src;
      dst=c.lut[index];
    }
    const auto raw=backend.capture();
    if(raw!=expected) {
      std::cerr<<"fractional dependent LUT mismatch pass="<<pass<<" mode="<<c.mode<<"\n";
      return 183;
    }
  }
  backend.end();
  vd_gl_asset_invalidate(0x6ffff300,6);
  return 0;
}

// Exercise the production fractional solid-command adapter with periodic
// weather particles, odd drawable dimensions and an independent center oracle.
static int scene_weather_commands()
{
  using namespace ff_render;
  constexpr int pw=12,ph=8,w=31,h=19;
  auto logical=std::make_shared<SurfaceStorage>(pw,ph,pw,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(w,h,w,Role::gpu);
  const SurfaceView l(logical),p(drawable);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(w,h,0,0,w,h,pw,ph,viewport)) return 210;
  GpuBackend backend;
  backend.begin(p,11);
  for(bool flipped : {false,true}) for(double alpha : {0.0,0.25,0.5,0.75,1.0}) {
    Command clear(Operation::clear,p); clear.color=11; backend.execute(clear);
    const double x=weather_predict_anchor(7,3,alpha,0.25,8);
    const double y=weather_predict_anchor(0,-2,alpha,-0.25,8);
    // Stock width 8, two-unit strips either side; one-unit particles.
    weather_repeats(x,8,-3,10,[&](double px) {
      weather_repeats(y,8,-1,8,[&](double py) {
        Command dot(Operation::rectangle,l);
        dot.area={0,0,1,1}; dot.color=73;
        dot.exactOrigin=true;
        dot.exactX16=residual_fixed(px+2);
        dot.exactY16=residual_fixed(flipped?7-py:py);
        Command projected(Operation::rectangle,p);
        if(!project_legacy_command(dot,p,viewport,pw,ph,projected))
          throw std::logic_error("weather fixture projection rejected");
        backend.execute(projected);
      });
    });
    const auto raw=backend.capture();
    if(raw.size()!=size_t(w)*h) return 211;
    for(int iy=0;iy<h;++iy) for(int ix=0;ix<w;++ix) {
      // Integer rational center comparison in quarter-picture units.
      // These phases are exact quarters; no renderer geometry helpers here.
      const int cx=(2*ix+1)*pw*2;
      const int cy=(2*iy+1)*ph*2;
      bool covered=false;
      for(int dx=-2;dx<=2;++dx) for(int dy=-2;dy<=2;++dy) {
        const int left=int(4*(7+3*alpha-0.25+2))+32*dx;
        const double anchor_y=-2*alpha+0.25;
        const int top=int(4*(flipped?7-anchor_y:anchor_y))+32*dy;
        if(cx>=left*w&&cx<(left+4)*w&&cy>=top*h&&cy<(top+4)*h)
          covered=true;
      }
      if(raw[size_t(iy)*w+ix]!=(covered?73:11)) {
        std::cerr<<"weather coverage mismatch "<<ix<<","<<iy<<" alpha="<<alpha<<" flipped="<<flipped<<"\n";
        return 212;
      }
    }
  }
  backend.end();
  return 0;
}

static int scene_terrain_seams()
{
  using namespace ff_render;
  auto drawable=std::make_shared<SurfaceStorage>(40,30,40,Role::gpu);
  const SurfaceView p(drawable);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(40,30,0,0,40,30,16,12,viewport)) return 171;
  GpuBackend backend;
  backend.begin(p,11);
  // Each tile has a distinct pair of row indices. Draw both traversal orders, so a
  // crack, an overlapping edge or an incorrect seam cannot hide behind
  // a later opaque tile. The oracle maps each drawable pixel center
  // back into the logical tile grid, independently of command projection.
  for(int k : {1,2,3,4}) {
    auto logical=std::make_shared<SurfaceStorage>(16*k,12*k,16*k,Role::cpu);
    const SurfaceView l(logical);
    for(int shift : {-49152,-16384,16384,49152}) for(bool reverse : {false,true}) {
      Command clear(Operation::clear,p); clear.color=11; backend.execute(clear);
      for(int i=0;i<80;++i) {
        const int j=reverse?79-i:i;
        const int x=-2+2*(j%10),y=-2+2*(j/10);
        const auto index=static_cast<uint8_t>(32+j);
        const auto lower=static_cast<uint8_t>(112+j);
        const bool object=(j%10+j/10)%2!=0;
        Command tile(Operation::sprite,l);
        tile.area={k*x,k*y,2*k,2*k}; tile.scale=k; tile.rows=2;
        tile.asset=0x6ffff100+j; tile.revision=1; tile.artworkType=0x100;
        tile.mirror=object?2:0;
        tile.definition={8,0,1,0,0,0,2,0,index,index,8,0,1,0,0,0,2,0,lower,lower,255,255};
        tile.exactOrigin=true;
        // Alternate terrain and object origin construction along every seam.
        // Both residuals are already picture pixels, including artwork scale.
        const auto origin=[&](int anchor,int phase) {
          const auto residual=object
            ? object_origin_fixed(int64_t(anchor)*65536,phase,k,anchor,0)
            : terrain_origin_fixed(phase,k,1.0,0);
          const int rounded=int(std::floor(double(residual)/65536));
          return exact_picture_origin(k*anchor+rounded,rounded,residual);
        };
        tile.exactX16=origin(x,-shift);
        tile.exactY16=origin(y,shift);
        Command scene(Operation::sprite,p);
        if(!project_legacy_command(tile,p,viewport,16*k,12*k,scene)) return 172;
        backend.execute(scene);
      }
      const auto raw=backend.capture();
      if(raw.size()!=1200) return 173;
      for(int y=0;y<30;++y) for(int x=0;x<40;++x) {
        const double delta=shift/65536.0;
        const int tx=int(std::floor(((x+0.5)/2.5-delta)/2))+1;
        const double wy=(y+0.5)/2.5+delta;
        const int ty=int(std::floor(wy/2))+1;
        if(tx<0||tx>=10||ty<0||ty>=8) return 175;
        // Mirror=2 reverses the encoded rows, not their geometry.
        const int row=int(std::floor(wy))-2*(ty-1);
        const bool mirrored=(tx+ty)%2!=0;
        const int expected=32+ty*10+tx+80*(row^(mirrored?1:0));
        if(raw[size_t(y)*40+x]!=expected) {
          std::fprintf(stderr,"terrain seam k=%d shift=%d reverse=%d pixel=(%d,%d) expected=%d actual=%u\n",
                       k,shift,int(reverse),x,y,expected,unsigned(raw[size_t(y)*40+x]));
          return 174;
        }
      }
    }
  }
  backend.end();
  vd_gl_asset_invalidate(0x6ffff100,80);
  return 0;
}

// A world object and terrain marker share the same camera residual.
// Their relative positions must survive projection without rounding each
// origin separately to legacy pixels. Include independent object motion.
static int scene_relative_motion()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(16,12,16,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(40,30,40,Role::gpu);
  const SurfaceView l(logical),p(drawable);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(40,30,0,0,40,30,16,12,viewport)) return 176;
  GpuBackend backend;
  backend.begin(p,11);
  for(int camera : {-49152,-16384,0,16384,49152})
    for(int motion : {0,8192,24576}) {
      Command clear(Operation::clear,p); clear.color=11; backend.execute(clear);
      for(int layer=0;layer<2;++layer) {
        // Even world origins avoid outer-edge pixel-center ties at 2.5x
        // when the camera displacement is exactly zero.
        const int x=layer?8:4,y=layer?8:4;
        const auto index=static_cast<uint8_t>(layer?43:27);
        Command sprite(Operation::sprite,l);
        sprite.area={x,y,2,2}; sprite.scale=1; sprite.rows=2;
        sprite.asset=0x6ffff200+layer; sprite.revision=1; sprite.artworkType=0x100;
        sprite.definition={8,0,1,0,0,0,2,0,index,index,8,0,1,0,0,0,2,0,index,index,255,255};
        sprite.exactOrigin=true;
        sprite.exactX16=int64_t(x)*65536-camera+(layer?motion:0);
        sprite.exactY16=int64_t(y)*65536+camera;
        Command scene(Operation::sprite,p);
        if(!project_legacy_command(sprite,p,viewport,16,12,scene)) return 177;
        backend.execute(scene);
      }
      const auto raw=backend.capture();
      if(raw.size()!=1200) return 178;
      for(int y=0;y<30;++y) for(int x=0;x<40;++x) {
        const double wx=(x+0.5)/2.5+camera/65536.0;
        const double wy=(y+0.5)/2.5-camera/65536.0;
        const double ox=wx-motion/65536.0;
        unsigned expected=11;
        if(wx>=4&&wx<6&&wy>=4&&wy<6) expected=27;
        if(ox>=8&&ox<10&&wy>=8&&wy<10) expected=43;
        if(raw[size_t(y)*40+x]!=expected) {
          std::fprintf(stderr,"scene relative motion: camera=%d motion=%d pixel=(%d,%d) expected=%u actual=%u\n",
                       camera,motion,x,y,expected,unsigned(raw[size_t(y)*40+x]));
          return 179;
        }
      }
    }
  backend.end();
  vd_gl_asset_invalidate(0x6ffff200,2);
  return 0;
}

// Independent parallax phases on the same drawable indexed target.
static int scene_parallax_layers()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(16,12,16,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(40,30,40,Role::gpu);
  const SurfaceView l(logical),p(drawable);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(40,30,0,0,40,30,16,12,viewport)) return 250;
  GpuBackend backend;
  backend.begin(p,11);
  const double speeds[]={0.25,0.5,1.0,1.5};
  for(int camera : {-49152,-16384,16384,49152}) {
    Command clear(Operation::clear,p); clear.color=11; backend.execute(clear);
    for(int layer=0;layer<4;++layer) {
      const int x=4,y=1+3*layer;
      const auto index=static_cast<uint8_t>(50+layer);
      const auto origin=[&](int anchor,int phase) {
        const int gather=plane_camera_pixels(phase,1,speeds[layer]);
        const auto residual=terrain_origin_fixed(phase,1,speeds[layer],gather);
        return exact_picture_origin(anchor-gather,0,residual);
      };
      Command tile(Operation::sprite,l);
      tile.area={x,y,2,2}; tile.scale=1; tile.rows=2;
      tile.asset=0x6ffff500+layer; tile.revision=1; tile.artworkType=0x100;
      tile.definition={8,0,1,0,0,0,2,0,index,index,8,0,1,0,0,0,2,0,index,index,255,255};
      tile.exactOrigin=true;
      tile.exactX16=origin(x,camera);
      // Exercise independent signed phases on both axes. At 2.5x an
      // unshifted odd y anchor hits an outer GL raster edge exactly at
      // a pixel center; that tie is not the parallax contract.
      tile.exactY16=origin(y,-camera);
      Command scene(Operation::sprite,p);
      if(!project_legacy_command(tile,p,viewport,16,12,scene)) return 251;
      backend.execute(scene);
    }
    const auto raw=backend.capture();
    if(raw.size()!=1200) return 252;
    for(int y=0;y<30;++y) for(int x=0;x<40;++x) {
      unsigned expected=11;
      for(int layer=0;layer<4;++layer) {
        const double wx=(x+0.5)/2.5+camera/65536.0*speeds[layer];
        const double wy=(y+0.5)/2.5-camera/65536.0*speeds[layer];
        if(wx>=4&&wx<6&&wy>=1+3*layer&&wy<3+3*layer) expected=50+layer;
      }
      if(raw[size_t(y)*40+x]!=expected) {
        std::fprintf(stderr,"parallax camera=%d pixel=(%d,%d) expected=%u actual=%u\n",
                     camera,x,y,expected,unsigned(raw[size_t(y)*40+x]));
        return 253;
      }
    }
  }
  backend.end();
  vd_gl_asset_invalidate(0x6ffff500,4);
  return 0;
}

// Distinct opaque neighbors expose cracks and overlapping coverage at exact
// pixel centers. This is separate from the independent parallax-speed test.
static int scene_parallax_boundary_coverage()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(16,12,16,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(40,30,40,Role::gpu);
  const SurfaceView l(logical);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(40,30,0,0,40,30,16,12,viewport)) return 254;
  // Keep the edge rule identical through immediate, atlas, and batched draws.
  for(int pipeline=0;pipeline<1;++pipeline) {
  // end() invalidates the visual root generation; reacquire a current view.
  const SurfaceView p(drawable);
  GpuBackend backend;
  backend.begin(p,11);
  // Odd logical origins at 5/2 projection land exactly on pixel centers.
  // Signed camera offsets move both axes through such boundaries.
  for(int camera : {-2,0,2}) for(bool reverse : {false,true}) {
    Command clear(Operation::clear,p); clear.color=11; backend.execute(clear);
    for(int i=0;i<4;++i) {
      const int j=reverse?3-i:i;
      const int x=5+2*(j%2),y=3+2*(j/2);
      const auto index=static_cast<uint8_t>(60+j);
      Command tile(Operation::sprite,l);
      tile.area={x,y,2,2}; tile.scale=1; tile.rows=2;
      tile.asset=0x6ffff540+j; tile.revision=1; tile.artworkType=0x100;
      tile.definition={8,0,1,0,0,0,2,0,index,index,8,0,1,0,0,0,2,0,index,index,255,255};
      tile.exactOrigin=true;
      tile.exactX16=int64_t(x-camera)*65536;
      tile.exactY16=int64_t(y+camera)*65536;
      Command scene(Operation::sprite,p);
      if(!project_legacy_command(tile,p,viewport,16,12,scene)) return 255;
      backend.execute(scene);
    }
    const auto raw=backend.capture();
    if(raw.size()!=1200) return 256;
    // Inverse rational mapping: 2*x+1 is twice the drawable center;
    // its logical coordinate is (2*x+1)/5. No production rounding helper.
    for(int y=0;y<30;++y) for(int x=0;x<40;++x) {
      const int wx=2*x+1+5*camera,wy=2*y+1-5*camera;
      unsigned expected=11;
      if(wx>=25&&wx<45&&wy>=15&&wy<35)
        expected=60+(wx-25)/10+2*((wy-15)/10);
      if(raw[size_t(y)*40+x]!=expected) {
        std::fprintf(stderr,"parallax boundary camera=%d reverse=%d pixel=(%d,%d) expected=%u actual=%u\n",
                     camera,int(reverse),x,y,expected,unsigned(raw[size_t(y)*40+x]));
        return 257;
      }
    }
  }
  backend.end();
  vd_gl_asset_invalidate(0x6ffff540,4);
  }
  return 0;
}

static int scene_rectangle_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(19,13,19,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(19,13,0,0,19,13,10,10,viewport)) return 117;
  Command rect(Operation::rectangle,SurfaceView(gpu));
  rect.color=37;
  if(!project_rectangle(rect,viewport,-1,1.2,6.3,8.1)) return 118;
  backend.execute(rect);
  Command effect(Operation::effect,SurfaceView(gpu));
  effect.lut.resize(256);
  for(int i=0;i<256;++i) effect.lut[i]=static_cast<unsigned char>(255-i);
  if(!project_rectangle(effect,viewport,4.1,0,12,4.2)) return 119;
  backend.execute(effect);
  const auto raw=backend.capture();
  for(int y=0;y<13;++y) for(int x=0;x<19;++x) {
    const double wx=(x+0.5)*10/19, wy=(y+0.5)*10/13;
    unsigned expected=wx>=-1 && wx<6.3 && wy>=1.2 && wy<8.1?37:11;
    if(wx>=4.1 && wx<12 && wy>=0 && wy<4.2) expected=255-expected;
    if(raw[size_t(y)*19+x]!=expected) return 120;
  }
  const auto old=rect.area;
  if(project_rectangle(rect,viewport,3,0,2,1) ||
     rect.area.x!=old.x || rect.area.w!=old.w) return 121;
  backend.end();
  return 0;
}

// Scene glyphs preserve the original mask and cache identity, even when
// rasterized at fractional origin and independently scaled drawable size.
static int scene_glyph_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(19,13,19,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(19,13,0,0,19,13,19,13,viewport)) return 122;
  Command glyph(Operation::glyph,SurfaceView(gpu));
  glyph.scale=3; glyph.area={0,0,6,6};
  glyph.coverage={1,0,0,1}; glyph.color=0; glyph.mirror=2;
  const ff_gpu::SceneSpriteGeometry g{81920,147456,7,5,{2,3,6,5}};
  if(!apply_scene_sprite_geometry(glyph,viewport,g)) return 123;
  backend.execute(glyph);
  const auto raw=backend.capture();
  for(int y=0;y<13;++y) for(int x=0;x<19;++x) {
    const double sx=(x+0.5-1.25)*2/7,sy=(7.25-y-0.5)*2/5;
    unsigned expected=11;
    if(x>=2 && x<8 && y>=3 && y<8 && sx>=0 && sx<2 && sy>=0 && sy<2 &&
       ((sx<1)==(sy<1))) expected=0;
    if(raw[size_t(y)*19+x]!=expected) return 124;
  }
  // Order-sensitive composition on the same indexed target. A solid
  // rectangle precedes a second glyph, then a LUT and an overlapping
  // sampled effect. The sample must see the post-LUT covered zero.
  Command solid(Operation::rectangle,SurfaceView(gpu));
  solid.color=37;
  if(!project_rectangle(solid,viewport,0.25,2.25,9.75,8.75)) return 216;
  backend.execute(solid);
  backend.execute(glyph);
  Command lut(Operation::effect,SurfaceView(gpu));
  lut.lut.resize(256);
  for(int i=0;i<256;++i) lut.lut[i]=static_cast<unsigned char>(255-i);
  if(!project_rectangle(lut,viewport,2.25,3.25,9.25,8.25)) return 217;
  backend.execute(lut);
  Command sampled(Operation::sampledEffect,SurfaceView(gpu));
  sampled.lut.resize(256);
  for(int i=0;i<256;++i) sampled.lut[i]=static_cast<unsigned char>((i+31)&255);
  // (6,3) is a covered zero in the vertically mirrored glyph.
  if(!project_sampled_effect(sampled,viewport,5.25,2.25,12.25,7.25,6.5,3.5))
    return 218;
  const auto before=vd_gl_frame_transfers();
  backend.execute(sampled);
  const auto after=vd_gl_frame_transfers();
  if(before.scene_readbacks!=after.scene_readbacks ||
     before.legacy_uploads!=after.legacy_uploads) return 219;
  const auto composed=backend.capture();
  if(composed.size()!=19u*13u) return 220;
  for(int y=0;y<13;++y) for(int x=0;x<19;++x) {
    const double px=x+0.5,py=y+0.5;
    const double sx=(px-1.25)*2/7,sy=(7.25-py)*2/5;
    unsigned expected=raw[size_t(y)*19+x];
    if(px>=0.25&&px<9.75&&py>=2.25&&py<8.75) expected=37;
    if(x>=2&&x<8&&y>=3&&y<8&&sx>=0&&sx<2&&sy>=0&&sy<2&&
       ((sx<1)==(sy<1))) expected=0;
    if(px>=2.25&&px<9.25&&py>=3.25&&py<8.25) expected=255-expected;
    if(px>=5.25&&px<12.25&&py>=2.25&&py<7.25) expected=30;
    if(composed[size_t(y)*19+x]!=expected) return 221;
  }
  backend.end();
  return 0;
}

// The sample is inside the written region: the entire operation must use
// the pre-command index, not the already transformed destination pixel.
static int scene_sampled_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(19,13,19,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(19,13,0,0,19,13,10,10,viewport)) return 125;
  Command seed(Operation::rectangle,SurfaceView(gpu));
  seed.area={5,4,1,1}; seed.color=7; backend.execute(seed);
  Command c(Operation::sampledEffect,SurfaceView(gpu));
  c.lut.resize(256);
  for(int i=0;i<256;++i) c.lut[i]=static_cast<unsigned char>((i+31)&255);
  if(!project_sampled_effect(c,viewport,1,2,7,8,3,3.5) ||
     c.sourceArea.x!=5||c.sourceArea.y!=4) return 126;
  const auto area=c.area;
  if(project_sampled_effect(c,viewport,0,0,10,10,10,3) ||
     c.area.x!=area.x||c.area.w!=area.w||c.sourceArea.x!=5) return 127;
  const auto before=vd_gl_frame_transfers();
  backend.execute(c);
  const auto after=vd_gl_frame_transfers();
  if(before.scene_readbacks!=after.scene_readbacks ||
     before.legacy_uploads!=after.legacy_uploads) return 128;
  const auto raw=backend.capture();
  for(int y=0;y<13;++y) for(int x=0;x<19;++x) {
    const double wx=(x+0.5)*10/19,wy=(y+0.5)*10/13;
    const unsigned expected=wx>=1&&wx<7&&wy>=2&&wy<8?38:11;
    if(raw[size_t(y)*19+x]!=expected) return 129;
  }
  backend.end();
  return 0;
}

// Overlapping, keyed scene snapshot copy with a clipped source.
static int scene_copy_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(20,12,20,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,12,0,0,20,12,10,6,viewport)) return 130;
  for(int x=0;x<20;++x) {
    Command stripe(Operation::rectangle,SurfaceView(gpu));
    stripe.area={x,0,1,12}; stripe.color=x; backend.execute(stripe);
  }
  Command c(Operation::copy,SurfaceView(gpu));
  c.copyOrder=CopyOrder::snapshot; c.transparent=0; c.keyedCopy=true;
  if(!project_copy(c,viewport,-1,0,1,1,7,4)) return 131;
  if(c.area.x!=4||c.area.y!=2||c.area.w!=12||c.area.h!=8||
     c.sourceArea.x!=0||c.sourceArea.y!=0) return 132;
  // Exact half tie: drawable translation -1.5 samples displacement -1.
  Command fractional=c;
  if(!project_copy(fractional,viewport,0.25,0,1,1,7,4)||
     fractional.area.x!=2||fractional.sourceArea.x!=1||
     fractional.sourceArea.y!=0) return 133;
  const auto before=vd_gl_frame_transfers();
  backend.execute(c);
  const auto after=vd_gl_frame_transfers();
  if(before.scene_readbacks!=after.scene_readbacks ||
     before.legacy_uploads!=after.legacy_uploads) return 134;
  const auto raw=backend.capture();
  for(int y=0;y<12;++y) for(int x=0;x<20;++x) {
    const unsigned expected=y>=2&&y<10&&x>4&&x<16?x-4:x;
    if(raw[size_t(y)*20+x]!=expected) return 135;
  }
  // Exercise fractional positive/negative offsets for both overlap orders.
  for(auto order : {CopyOrder::snapshot,CopyOrder::legacyRows})
    for(double delta : {-1.75,-1.5,-1.25,0.25,0.5,0.75}) {
      std::vector<uint8_t> initial(240);
      for(int x=0;x<20;++x) {
        Command stripe(Operation::rectangle,SurfaceView(gpu));
        stripe.area={x,0,1,12}; stripe.color=x; backend.execute(stripe);
        for(int y=0;y<12;++y) initial[size_t(y)*20+x]=x;
      }
      Command copy(Operation::copy,SurfaceView(gpu));
      copy.copyOrder=order; copy.transparent=0; copy.keyedCopy=true;
      if(!project_copy(copy,viewport,2+delta/2,1,2,1,5,3)) return 162;
      backend.execute(copy);
      auto expected=initial;
      for(int y=2;y<8;++y) for(int x=4;x<14;++x) {
        const int source=int(std::floor(x+0.5+delta));
        const auto i=size_t(y)*20+source;
        const auto v=order==CopyOrder::snapshot?initial[i]:expected[i];
        if(v) expected[size_t(y)*20+x]=v;
      }
      if(backend.capture()!=expected) return 163;
    }
  backend.end();
  return 0;
}

// A leftward source offset creates a dependency chain: a snapshot would
// produce different indices from the required ordered copy.
static int scene_shadow_commands()
{
  using namespace ff_render;
  auto gpu=std::make_shared<SurfaceStorage>(16,12,16,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  for(int x=0;x<16;++x) {
    Command stripe(Operation::rectangle,SurfaceView(gpu));
    stripe.area={x,0,1,12}; stripe.color=x; backend.execute(stripe);
  }
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(16,12,0,0,16,12,16,12,viewport)) return 136;
  Command c(Operation::sprite,SurfaceView(gpu));
  c.artworkType=0x100; c.mode=4; c.scale=1; c.rows=2;
  c.area={0,0,2,2};
  c.definition={8,0,1,0,0,0,2,0,3,8,7,0,1,0,0,0,254,255,9,255,255};
  c.shadowDrawable=true; c.shadowDx=-1;
  const ff_gpu::SceneSpriteGeometry g{147456,212992,5,3.5,{0,0,16,12}};
  if(!apply_scene_sprite_geometry(c,viewport,g)) return 137;
  const auto before=vd_gl_frame_transfers();
  backend.execute(c);
  const auto after=vd_gl_frame_transfers();
  if(before.scene_readbacks!=after.scene_readbacks ||
     before.legacy_uploads!=after.legacy_uploads) return 138;
  const auto raw=backend.capture();
  for(int y=0;y<12;++y) for(int x=0;x<16;++x) {
    const unsigned expected=y>=3&&y<7&&x>=2&&x<7?1:x;
    if(raw[size_t(y)*16+x]!=expected) return 139;
  }
  // The RLE has two literal texels in row zero and one fill run in
  // row one. Visit original texel order, then covered drawable pixels
  // in each texel/run. A mirrored sprite reverses the row positions,
  // not the traversal of the encoded rows.
  for(int flip : {0,2}) for(int dy : {-1,1}) for(int dx : {-1,0,1}) {
    std::vector<uint8_t> expected(16*12);
    for(int y=0;y<12;++y) for(int x=0;x<16;++x) {
      Command seed(Operation::rectangle,SurfaceView(gpu));
      seed.area={x,y,1,1}; seed.color=y*16+x;
      backend.execute(seed);
      expected[size_t(y)*16+x]=seed.color;
    }
    c.mirror=flip; c.shadowDx=dx; c.shadowDy=dy;
    const auto transfers=vd_gl_frame_transfers();
    backend.execute(c);
    const auto finished=vd_gl_frame_transfers();
    if(transfers.scene_readbacks!=finished.scene_readbacks ||
       transfers.legacy_uploads!=finished.legacy_uploads) return 222;
    for(int row=0;row<2;++row) {
      const int destRow=flip?1-row:row;
      const int runs=row==0?2:1;
      for(int run=0;run<runs;++run) {
        const double left=2.25+(row==0?run*2.5:0.0);
        const double right=left+(row==0?2.5:5.0);
        const double top=3.25+destRow*1.75, bottom=top+1.75;
        for(int y=0;y<12;++y) for(int x=0;x<16;++x)
          if(x+0.5>=left&&x+0.5<right&&y+0.5>=top&&y+0.5<bottom)
            expected[size_t(y)*16+x]=expected[size_t(y+dy)*16+x+dx];
      }
    }
    if(backend.capture()!=expected) return 223;
  }
  backend.end();
  return 0;
}

static int scene_logical_commands()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::cpu);
  auto gpu=std::make_shared<SurfaceStorage>(20,14,20,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,14,0,0,20,14,10,8,viewport)) return 140;
  auto sub=SurfaceView(logical).subview({2,2,4,4});
  Command clear(Operation::clear,sub); clear.color=9;
  Command scene(Operation::rectangle,SurfaceView(gpu));
  if(!project_legacy_command(clear,SurfaceView(gpu),viewport,10,8,scene))
    return 141;
  backend.execute(scene);
  Command glyph(Operation::glyph,sub);
  glyph.area={1,1,2,2}; glyph.coverage={1,0,0,1}; glyph.color=0;
  if(!project_legacy_command(glyph,SurfaceView(gpu),viewport,10,8,scene))
    return 142;
  backend.execute(scene);
  const auto raw=backend.capture();
  for(int y=0;y<14;++y) for(int x=0;x<20;++x) {
    unsigned expected=x>=4&&x<12&&y>=3&&y<10?9:11;
    // Glyph quad: x=[6,10), y=[5.25,8.75). No sample lies on
    // a quad edge or an internal texel boundary.
    if(x>=6&&x<10&&y>=5&&y<9&&
       ((x+0.5<8)==(y+0.5<7))) expected=0;
    if(raw[size_t(y)*20+x]!=expected) return 143;
  }
  backend.end();
  return 0;
}

// Independent logical source/destination subviews alias one drawable root.
static int scene_logical_source_commands()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::cpu);
  auto gpu=std::make_shared<SurfaceStorage>(20,16,20,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,16,0,0,20,16,10,8,viewport)) return 144;
  auto src=SurfaceView(logical).subview({1,1,4,4});
  auto dst=SurfaceView(logical).subview({3,2,4,4});
  Command seed(Operation::rectangle,src); seed.area={1,1,1,1}; seed.color=7;
  Command scene(Operation::rectangle,SurfaceView(gpu));
  if(!project_legacy_command(seed,SurfaceView(gpu),viewport,10,8,scene)) return 145;
  backend.execute(scene);
  Command sampled(Operation::sampledEffect,dst);
  sampled.source=src; sampled.sourceArea={1,1,1,1}; sampled.area={0,0,2,2};
  sampled.lut.resize(256);
  for(int i=0;i<256;++i) sampled.lut[i]=static_cast<unsigned char>((i+31)&255);
  if(!project_legacy_command(sampled,SurfaceView(gpu),viewport,10,8,scene) ||
     scene.sourceArea.x!=5||scene.sourceArea.y!=5) return 146;
  backend.execute(scene);
  Command copy(Operation::copy,dst);
  copy.source=src; copy.sourceArea={1,1,2,2}; copy.area={1,2,2,2};
  if(!project_legacy_command(copy,SurfaceView(gpu),viewport,10,8,scene)) return 147;
  backend.execute(scene);
  const auto raw=backend.capture();
  auto prior=[](int x,int y) {
    if(x>=6&&x<10&&y>=4&&y<8) return 38;
    if(x>=4&&x<6&&y>=4&&y<6) return 7;
    return 11;
  };
  for(int y=0;y<16;++y) for(int x=0;x<20;++x) {
    const int expected=x>=8&&x<12&&y>=8&&y<12?prior(x-4,y-4):prior(x,y);
    if(raw[size_t(y)*20+x]!=expected) return 148;
  }
  backend.end();
  return 0;
}

// Exact logical origin is independent of the rounded parity rectangle.
// Test negative subview-local positions and nonuniform drawable scale.
static int logical_sprite_origin_projection()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(20,12,20,Role::gpu);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,12,0,0,20,12,10,8,viewport)) return 166;
  const auto sub=SurfaceView(logical).subview({2,2,5,4});
  Command sprite(Operation::sprite,sub);
  sprite.area={0,1,2,2};
  sprite.exactOrigin=true;
  sprite.exactX16=-16384; sprite.exactY16=81920;
  Command projected(Operation::rectangle,SurfaceView(drawable));
  if(!project_legacy_command(sprite,SurfaceView(drawable),viewport,10,8,projected)||
     projected.x16!=229376||projected.y16!=319488||
     projected.drawW!=4||projected.drawH!=3||
     projected.area.w!=2||projected.area.h!=2||
     projected.clip.x!=4||projected.clip.y!=3||
     projected.clip.w!=10||projected.clip.h!=6||
     projected.exactOrigin||projected.exactX16||projected.exactY16)
    return 167;
  if(sprite.area.x!=0||sprite.area.y!=1||!sprite.exactOrigin) return 168;
  sprite.exactOrigin=false;
  if(!project_legacy_command(sprite,SurfaceView(drawable),viewport,10,8,projected)||
     projected.x16!=4*65536||projected.y16!=294912) return 169;
  sprite.op=Operation::effect; sprite.exactOrigin=true;
  if(project_legacy_command(sprite,SurfaceView(drawable),viewport,10,8,projected))
    return 170;
  // A low-resolution ship and its independently trimmed attachment must
  // project to a stable relative position, even across a half-pixel tie.
  auto half=std::make_shared<SurfaceStorage>(5,4,5,Role::gpu);
  if(!ff_gpu::viewport_from_world(5,4,0,0,5,4,5,4,viewport)) return 170;
  Command hull(Operation::sprite,SurfaceView(logical));
  hull.area={0,0,4,4}; hull.exactOrigin=true;
  Command weapon=hull; weapon.spriteCropX=1; weapon.spriteCropY=-1;
  Command bodyOut(Operation::rectangle,SurfaceView(half)), weaponOut=bodyOut;
  for(int camera=-131072;camera<=131072;camera+=16384)
    for(int position=-131072;position<=131072;position+=8192) {
      hull.exactX16=position-camera; hull.exactY16=position+camera;
      hull.groundLock=std::pair<int64_t,int64_t>{camera,-camera};
      weapon.exactX16=hull.exactX16+65536; weapon.exactY16=hull.exactY16-65536;
      weapon.groundLock=hull.groundLock;
      if(!project_legacy_command(hull,SurfaceView(half),viewport,10,8,bodyOut)||
         !project_legacy_command(weapon,SurfaceView(half),viewport,10,8,weaponOut)||
         weaponOut.x16-bodyOut.x16!=32768||weaponOut.y16-bodyOut.y16!=-32768)
        return 170;
    }
  return 0;
}

static int logical_shadow_projection()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::cpu);
  auto gpu=std::make_shared<SurfaceStorage>(20,16,20,Role::gpu);
  const auto root=SurfaceView(logical);
  Command c(Operation::sprite,root.subview({3,2,4,4}));
  c.source=root; c.mode=4; c.area={0,0,2,2};
  c.legacyShadow=true; c.legacyShadowDx=-2; c.legacyShadowDy=1;
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,16,0,0,20,16,10,8,viewport)) return 149;
  Command out(Operation::rectangle,SurfaceView(gpu));
  if(!project_legacy_command(c,SurfaceView(gpu),viewport,10,8,out)||
     !out.shadowDrawable||out.shadowDx!=-4||out.shadowDy!=2||
     out.x16!=6*65536||out.y16!=4*65536) return 150;
  c.legacyShadow=false;
  if(project_legacy_command(c,SurfaceView(gpu),viewport,10,8,out)) return 151;
  c.legacyShadow=true; c.legacyShadowDx=11;
  if(project_legacy_command(c,SurfaceView(gpu),viewport,10,8,out)) return 152;
  // Nonuniform fractional scale, including signed half ties.
  auto fractional=std::make_shared<SurfaceStorage>(17,12,17,Role::gpu);
  if(!ff_gpu::viewport_from_world(17,12,0,0,17,12,10,8,viewport)) return 164;
  for(int dx : {-3,-2,-1,0,1,2,3}) for(int dy : {-3,-1,0,1,3}) {
    c.legacyShadowDx=dx; c.legacyShadowDy=dy;
    if(!project_legacy_command(c,SurfaceView(fractional),viewport,10,8,out)||
       !out.shadowDrawable||out.shadowDx!=int(std::floor(dx*17.0/10+0.5))||
       out.shadowDy!=int(std::floor(dy*12.0/8+0.5))||
       out.coordinates!=Coordinates::exact16)
      return 165;
  }
  return 0;
}

static int scene_external_copy_commands()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::gpu);
  auto drawable=std::make_shared<SurfaceStorage>(20,16,20,Role::gpu);
  auto source=std::make_shared<SurfaceStorage>(4,3,6,Role::cpu);
  auto* bytes=source->cpuWrite();
  bytes[7]=0; bytes[8]=41; bytes[13]=42; bytes[14]=43;
  logical->gpuWritten();
  const SurfaceView l(logical),p(drawable);
  GpuBackend gpu;
  gpu.begin(p,11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,16,0,0,20,16,10,8,viewport)) return 160;
  SceneCommandBackend scene(l,p,gpu,viewport);
  Command c(Operation::copy,l.subview({2,1,5,5}));
  c.source=SurfaceView(source).subview({1,1,2,2});
  c.sourceArea={0,0,2,2}; c.area={1,1,2,2}; c.transparent=0;
  scene.execute(c);
  const auto raw=gpu.capture();
  for(int y=0;y<16;++y) for(int x=0;x<20;++x) {
    unsigned char expected=11;
    if(x>=6&&x<10&&y>=4&&y<8) {
      const unsigned char values[]={0,41,42,43};
      const auto v=values[(y-4)/2*2+(x-6)/2];
      if(v) expected=v;
    }
    if(raw[size_t(y)*20+x]!=expected) return 161;
  }
  gpu.end();
  return 0;
}

// Model the device's frame-boundary scene target replacement. Logical
// views survive a drawable resize; the retired drawable generation does not.
static int scene_resize_commands()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::gpu);
  logical->gpuWritten();
  const SurfaceView l(logical), nested=l.subview({2,1,4,4});
  const auto before=vd_gl_frame_transfers();
  GpuBackend gpu;
  SurfaceView retired;
  std::uint64_t retired_generation=0;
  for(int cycle=0;cycle<3;++cycle) {
    const int w=20+cycle*10,h=16+cycle*8;
    SurfaceView drawable(std::make_shared<SurfaceStorage>(w,h,w,Role::gpu));
    gpu.begin(drawable,11);
    const auto generation=vd_gl_scene_generation();
    if(retired.storage) {
      try { retired.validate(); return 184; } catch(const std::logic_error&) {}
      if(retired.storage->valid()) return 185;
      if(generation==retired_generation) return 211;
    }
    // A device resize must wait for the next acquisition, not replace an
    // active scene or destroy its completed commands.
    if(vd_gl_scene_resize(w+1,h+1) || vd_gl_scene_resize(0,h) ||
       vd_gl_scene_generation()!=generation || !vd_gl_scene_active()) return 212;
    drawable.validate();
    ff_gpu::RenderViewport viewport{};
    if(!ff_gpu::viewport_from_world(w,h,0,0,w,h,10,8,viewport)) return 186;
    {
      SceneCommandBackend scene(l,drawable,gpu,viewport);
      ScopedRenderTarget binding(l,drawable,scene);
      CpuBackend cpu;
      Command rect(Operation::rectangle,nested);
      rect.area={1,1,2,2}; rect.color=42;
      ScopedRenderTarget::execute(rect,cpu);
      if(!ScopedRenderTarget::sceneOwns(nested)) return 187;
      const auto raw=ScopedRenderTarget::capture(l);
      if(raw.size()!=size_t(w)*h) return 188;
      const int k=cycle+2;
      for(int y=0;y<h;++y) for(int x=0;x<w;++x)
        if(raw[size_t(y)*w+x]!=(x>=3*k&&x<5*k&&y>=2*k&&y<4*k?42:11))
          return 189;
    }
    gpu.end();
    retired=drawable;
    retired_generation=generation;
    // Keeping the existing drawable size must not retire another generation.
    if(!vd_gl_scene_resize(w,h) || vd_gl_scene_generation()!=generation ||
       vd_gl_scene_active()) return 213;
    nested.validate();
    if(ScopedRenderTarget::active()||!logical->gpuOwned()) return 190;
  }
  const auto after=vd_gl_frame_transfers();
  if(after.legacy_uploads!=before.legacy_uploads||
     after.uploaded_pixels!=before.uploaded_pixels||
     after.scene_readbacks-before.scene_readbacks!=3||
     after.readback_pixels-before.readback_pixels!=320+720+1280) return 191;
  logical->invalidateGpu();
  return 0;
}

static int scene_scoped_commands()
{
  using namespace ff_render;
  auto logical=std::make_shared<SurfaceStorage>(10,8,10,Role::gpu);
  auto drawable=std::make_shared<SurfaceStorage>(20,16,20,Role::gpu);
  logical->gpuWritten();
  const SurfaceView l(logical),p(drawable);
  GpuBackend gpu;
  gpu.begin(p,11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(20,16,0,0,20,16,10,8,viewport)) return 153;
  // A top-left partial drawable view is not a scene framebuffer root.
  ff_gpu::RenderViewport partial{};
  if(!ff_gpu::viewport_from_world(20,16,0,0,10,8,10,8,partial)) return 193;
  try {
    SceneCommandBackend rejected(l,p.subview({0,0,10,8}),gpu,partial);
    return 194;
  } catch(const std::logic_error&) {}
  SceneCommandBackend scene(l,p,gpu,viewport);
  {
    ScopedRenderTarget binding(l,p,scene);
    CpuBackend cpu;
    Command c(Operation::rectangle,l.subview({2,1,4,4}));
    c.area={1,1,2,2}; c.color=42;
    ScopedRenderTarget::execute(c,cpu);
    try { l.cpuRead(); return 154; } catch(const std::logic_error&) {}
    const auto bounds=ScopedRenderTarget::captureBounds(l);
    if(bounds.w!=20 || bounds.h!=16) return 246;
    const auto raw=ScopedRenderTarget::capture(l);
    if(raw.size()!=size_t(bounds.w)*bounds.h) return 155;
    for(int y=0;y<16;++y) for(int x=0;x<20;++x)
      if(raw[size_t(y)*20+x]!=(x>=6&&x<10&&y>=4&&y<8?42:11)) return 156;
    // Nested logical view clips a fractional sprite, without changing
    // sampling phase. Covered index zero differs from transparent texels.
    const auto nested=l.subview({1,1,7,6}).subview({1,1,3,3});
    Command sprite(Operation::sprite,nested);
    sprite.asset=0x6fff4200; sprite.revision=1; sprite.artworkType=0x100;
    sprite.rows=2; sprite.scale=2; sprite.area={-1,0,4,4};
    sprite.exactOrigin=true;
    sprite.exactX16=-49152; sprite.exactY16=-16384;
    sprite.definition={8,0,1,0,0,0,2,0,0,7,7,0,1,0,1,0,1,0,9,255,255};
    for(int flip : {0,2}) {
      Command reset(Operation::clear,l);
      reset.color=11;
      ScopedRenderTarget::execute(reset,cpu);
      sprite.mirror=flip;
      ScopedRenderTarget::execute(sprite,cpu);
      const auto image=ScopedRenderTarget::capture(l);
      if(image.size()!=320) return 214;
      // Physical origin (2.5,3.5), extent 8x8; nested clip [4,10)x[4,10).
      for(int y=0;y<16;++y) for(int x=0;x<20;++x) {
        unsigned expected=11;
        const double sx=(x+0.5-2.5)/4, sy=(y+0.5-3.5)/4;
        if(x>=4&&x<10&&y>=4&&y<10&&sx>=0&&sx<2&&sy>=0&&sy<2) {
          const int row=flip?1-int(sy):int(sy);
          if(row==0) expected=sx<1?0:7;
          else if(sx>=1) expected=9;
        }
        if(image[size_t(y)*20+x]!=expected) {
          std::cerr<<"fractional sprite mismatch flip="<<flip<<" x="<<x<<" y="<<y
                   <<" expected="<<expected<<" actual="<<unsigned(image[size_t(y)*20+x])<<"\n";
          return 215;
        }
      }
    }
    vd_gl_asset_invalidate(sprite.asset,1);
    auto separate=std::make_shared<SurfaceStorage>(2,2,2,Role::cpu);
    Command clear(Operation::clear,SurfaceView(separate)); clear.color=3;
    ScopedRenderTarget::execute(clear,cpu);
    if(separate->cpuRead()[0]!=3) return 157;
    Command unsupported(Operation::present,l);
    try { ScopedRenderTarget::execute(unsupported,cpu); return 158; }
    catch(const std::logic_error&) {}
  }
  gpu.end(); logical->invalidateGpu();
  if(ScopedRenderTarget::active()) return 159;
  return 0;
}

static int mixed_commands()
{
  using namespace ff_render;
  auto cpu=std::make_shared<SurfaceStorage>(17,19,23);
  auto gpu=std::make_shared<SurfaceStorage>(17,19,23,Role::gpu);
  CpuBackend reference;
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),29);
  Command clear(Operation::clear,SurfaceView(cpu));
  clear.color=29; reference.execute(clear);
  auto submit=[&](Command c) {
    reference.execute(c);
    c.destination.storage=gpu; c.destination.generation=gpu->generation();
    c.source.storage=gpu; c.source.generation=gpu->generation();
    backend.execute(c);
  };
  auto view=SurfaceView(cpu).subview({2,3,12,13}).subview({1,1,10,11});
  Command rect(Operation::rectangle,view);
  rect.area={0,0,8,5}; rect.color=7; submit(rect);
  rect.area={2,1,3,3}; rect.color=0; submit(rect);
  Command effect(Operation::effect,view);
  effect.area={1,0,6,4}; effect.lut.resize(256);
  for(int i=0;i<256;++i) effect.lut[i]=static_cast<uint8_t>(255-i);
  submit(effect);
  submit(effect); // reuse the same LUT, including dependent destination reads
  effect.lut[7]=91;
  submit(effect); // same address and size, changed bytes
  Command copy(Operation::copy,view);
  copy.sourceArea={0,0,6,4}; copy.area={1,2,6,4};
  copy.copyOrder=CopyOrder::legacyRows; submit(copy);
  copy.sourceArea={1,2,5,1}; copy.area={2,2,5,1};
  copy.transparent=29; submit(copy);
  copy.copyOrder=CopyOrder::snapshot;
  copy.sourceArea={0,0,7,5}; copy.area={1,1,7,5};
  submit(copy);
  submit(effect); // a no-LUT copy must not invalidate the palette LUT
  // Exercise the same command stream with the independent legacy walker.
  Command sprite(Operation::sprite,SurfaceView(cpu));
  sprite.definition={8,0,1,0,0,0,2,0,0,7,7,0,1,0,1,0,1,0,9,255,255};
  sprite.asset=0x100000; sprite.revision=1; sprite.artworkType=0x100;
  sprite.rows=2; sprite.scale=2;
  for(int mode : {0,1,2,3,5,6}) {
    sprite.mode=mode; sprite.color=77; sprite.mirror=(mode%2)?2:0;
    sprite.area={mode-2,mode+1,4,4};
    sprite.lut.resize(mode==2 || mode==3?256:mode==5 || mode==6?65536:0);
    for(size_t i=0;i<sprite.lut.size();++i)
      sprite.lut[i]=static_cast<uint8_t>((3*(i/256)+5*(i%256))&255);
    const auto a=sprite.area;
    rle={a.x,a.y,a.w,a.h,sprite.mirror,0,sprite.definition.data(),17,19,23,cpu->cpuWrite()};
    intptr_t uses=mode==1?reinterpret_cast<intptr_t>(&sprite.color):
                  mode==0?0:reinterpret_cast<intptr_t>(sprite.lut.data());
    _uniput_scaled(mode,uses,2,2);
    rle.def=nullptr; rle.scr_adr=nullptr;
    auto gpuSprite=sprite;
    gpuSprite.destination=SurfaceView(gpu); gpuSprite.source=gpuSprite.destination;
    backend.execute(gpuSprite);
  }
  // Nested view clip cuts through scaled texels. The CPU walker receives
  // the same clipped destination as its own local surface.
  sprite.mode=0; sprite.lut.clear(); sprite.mirror=2;
  auto inner=view.subview({2,2,4,3});
  sprite.area={-1,-1,4,4};
  rle={-1,-1,4,4,2,0,sprite.definition.data(),4,3,23,inner.cpuWrite()};
  _uniput_scaled(0,0,2,2);
  rle.def=nullptr; rle.scr_adr=nullptr;
  auto clipped=sprite;
  clipped.destination=SurfaceView(gpu).subview({3,4,10,11});
  clipped.source=clipped.destination;
  clipped.clip={2,2,4,3}; clipped.area={1,1,4,4};
  backend.execute(clipped);
  vd_gl_asset_invalidate(sprite.asset,6);
  Command subclear(Operation::clear,view.subview({0,8,4,2}));
  subclear.color=91; submit(subclear);
  auto actual=backend.capture();
  for(int y=0;y<19;++y)
    if(!std::equal(actual.data()+y*17,actual.data()+(y+1)*17,
                   cpu->cpuRead()+y*23)) return 40;
  // Unsupported operations fail closed and invalidate outstanding views.
  auto stale=SurfaceView(gpu);
  try {
    backend.execute(Command(Operation::present,stale));
    return 41;
  } catch(const std::logic_error&) {}
  if(gpu->valid()) return 42;
  try { stale.validate(); return 43; } catch(const std::logic_error&) {}
  return 0;
}

static int shadow_commands()
{
  using namespace ff_render;
  constexpr int w=16,h=16;
  auto cpu=std::make_shared<SurfaceStorage>(w,h,w);
  auto gpu=std::make_shared<SurfaceStorage>(w,h,w,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),0);
  for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
    const auto v=static_cast<uint8_t>(y*w+x);
    cpu->cpuWrite()[y*w+x]=v;
    Command pixel(Operation::rectangle,SurfaceView(gpu));
    pixel.area={x,y,1,1}; pixel.color=v; backend.execute(pixel);
  }
  Command shadow(Operation::sprite,SurfaceView(gpu));
  shadow.mode=4; shadow.artworkType=0x100; shadow.rows=2; shadow.scale=2;
  shadow.definition={13,0,2,0,0,0,2,0,3,8,1,0,254,255,9,
                     7,0,1,0,0,0,251,255,4,255,255};
  shadow.area={3,3,10,4};
  for(int offset : {-17,-1,1,17}) for(int mirror : {0,2}) {
    shadow.legacyShadow=true; shadow.legacyShadowDx=offset%w; shadow.legacyShadowDy=offset/w; shadow.mirror=mirror;
    auto* bytes=cpu->cpuWrite();
    rle={3,3,10,4,mirror,4,shadow.definition.data(),w,h,w,bytes};
    _uniput_scaled(4,reinterpret_cast<intptr_t>(bytes)+offset,2,2);
    rle.def=nullptr; rle.scr_adr=nullptr;
    backend.execute(shadow);
    auto actual=backend.capture();
    if(!std::equal(actual.begin(),actual.end(),cpu->cpuRead())) return 44;
  }
  // A raw byte offset could wrap to zero if the row delta were not checked first.
  shadow.legacyShadowDx=0;
  shadow.legacyShadowDy=std::numeric_limits<int64_t>::min();
  try {
    backend.execute(shadow);
    return 249;
  } catch(const std::logic_error&) {}
  return 0;
}

static int ownership_commands()
{
  using namespace ff_render;
  auto storage=std::make_shared<SurfaceStorage>(7,5,7,Role::gpu);
  auto root=SurfaceView(storage);
  GpuBackend backend;
  backend.begin(root,9);
  if(!storage->gpuOwned()) return 45;
  {
    const auto generation=storage->generation();
    const auto scene=vd_gl_scene_generation();
    GpuBackend contender;
    auto other=std::make_shared<SurfaceStorage>(9,7,9,Role::gpu);
    try { contender.begin(root,0); return 71; } catch(const std::logic_error&) {}
    try { contender.begin(SurfaceView(other),0); return 72; } catch(const std::logic_error&) {}
    if(storage->generation()!=generation || vd_gl_scene_generation()!=scene ||
       !storage->gpuOwned() || backend.capture()[0]!=9) return 73;
  }
  try { root.cpuRead(); return 46; } catch(const std::logic_error&) {}
  Command rect(Operation::rectangle,root);
  rect.area={1,2,4,2}; rect.color=77; backend.execute(rect);
  if(backend.capture()[2*7+1]!=77 || backend.capture()[0]!=9) return 48;
  // Destroy the indexed target while a pass owns it; the pass and its
  // views are dead afterwards, and a new pass on the storage starts clean.
  vd_gl_scene_free();
  try { backend.execute(rect); return 50; } catch(const std::logic_error&) {}
  if(storage->valid()) return 51;
  try { root.validate(); return 53; } catch(const std::logic_error&) {}
  backend.begin(SurfaceView(storage),12);
  if(backend.capture()[0]!=12) return 54;
  backend.end();
  return 0;
}

static int external_copy_commands()
{
  using namespace ff_render;
  auto src=std::make_shared<SurfaceStorage>(11,9,15);
  auto cpu=std::make_shared<SurfaceStorage>(17,13,21);
  auto gpu=std::make_shared<SurfaceStorage>(17,13,21,Role::gpu);
  for(int y=0;y<9;++y) for(int x=0;x<15;++x)
    src->cpuWrite()[y*15+x]=static_cast<uint8_t>((x+3*y)%13);
  CpuBackend reference;
  Command clear(Operation::clear,SurfaceView(cpu)); clear.color=99;
  reference.execute(clear);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),99);
  auto view=SurfaceView(cpu).subview({2,3,12,9});
  Command copy(Operation::copy,view);
  copy.source=SurfaceView(src).subview({1,2,8,6});
  copy.sourceArea={2,1,5,4}; copy.area={1,1,5,4};
  copy.cacheCopySource=true;
  for(int key : {-1,0,7}) {
    copy.transparent=key; copy.keyedCopy=key>=0;
    copy.copyOrder=key<0?CopyOrder::snapshot:CopyOrder::legacyRows;
    reference.execute(copy);
    auto draw=copy;
    draw.destination=SurfaceView(gpu).subview({2,3,12,9});
    backend.execute(draw);
    backend.execute(draw); // unchanged source must remain reusable
    // Mutate the source between commands: the cache must see the new bytes.
    src->cpuWrite()[3*15+3]=static_cast<uint8_t>(40+key);
    ++copy.area.x;
  }
  auto actual=backend.capture();
  backend.end();
  for(int y=0;y<13;++y)
    if(!std::equal(actual.data()+y*17,actual.data()+(y+1)*17,
                   cpu->cpuRead()+y*21)) return 55;
  return 0;
}

extern "C" char font_hi;
extern "C" void _font_put_char(void*,int,unsigned char*,int,int);
extern "C" void _font_put_char_scaled(void*,int,unsigned char*,int,int,int);

static int glyph_commands()
{
  using namespace ff_render;
  auto cpu=std::make_shared<SurfaceStorage>(41,39,45);
  auto gpu=std::make_shared<SurfaceStorage>(41,39,45,Role::gpu);
  GpuBackend backend;
  backend.begin(SurfaceView(gpu),99);
  for(int y=0;y<39;++y) std::memset(cpu->cpuWrite()+y*45,99,41);
  for(int k : {1,2}) for(int flip : {0,2}) {
    Command glyph(Operation::glyph,SurfaceView(gpu).subview({1,1,39,37}));
    glyph.area={2+k,2+flip*8,8*k,8*k};
    glyph.scale=k; glyph.mirror=flip; glyph.color=flip?17:0;
    glyph.coverage.assign(64,0);
    const int c=flip?164:65;
    _font_put_char(&font_hi,c,glyph.coverage.data(),8,1);
    auto* dst=cpu->cpuWrite()+(1+glyph.area.y+(flip?8*k-1:0))*45+1+glyph.area.x;
    _font_put_char_scaled(&font_hi,c,dst,flip?-45:45,glyph.color,k);
    backend.execute(glyph);
    // Same mask, different ink: cache identity excludes color and scale.
    glyph.color=42;
    _font_put_char_scaled(&font_hi,c,dst,flip?-45:45,glyph.color,k);
    backend.execute(glyph);
  }
  auto actual=backend.capture();
  backend.end();
  for(int y=0;y<39;++y)
    if(!std::equal(actual.data()+y*41,actual.data()+(y+1)*41,cpu->cpuRead()+y*45)) return 56;
  return 0;
}

static int sampled_effect_commands()
{
  using namespace ff_render;
  SurfaceView cpuRoot(std::make_shared<SurfaceStorage>(13,11,17));
  SurfaceView gpuRoot(std::make_shared<SurfaceStorage>(13,11,13,Role::gpu));
  CpuBackend cpu;
  GpuBackend gpu;
  gpu.begin(gpuRoot,19);
  Command clear(Operation::clear,cpuRoot); clear.color=19; cpu.execute(clear);
  auto cv=cpuRoot.subview({3,2,7,6}), gv=gpuRoot.subview({3,2,7,6});
  auto both=[&](Command c) {
    cpu.execute(c);
    c.destination=gv; c.source=gv;
    gpu.execute(c);
  };
  Command rect(Operation::rectangle,cv);
  rect.area={2,2,1,1}; rect.color=7; both(rect);
  rect.area={3,3,1,1}; rect.color=41; both(rect);
  Command effect(Operation::sampledEffect,cv);
  effect.area={2,2,2,2}; effect.sourceArea={3,3,1,1};
  effect.lut.resize(256);
  for(int i=0;i<256;++i) effect.lut[i]=uint8_t(i+11);
  const auto before=vd_gl_frame_transfers();
  both(effect);
  effect.sourceArea={2,2,1,1}; both(effect);
  const auto after=vd_gl_frame_transfers();
  if(after.scene_readbacks!=before.scene_readbacks || after.uploaded_pixels!=before.uploaded_pixels) return 83;
  const auto out=gpu.capture();
  for(int y=0;y<11;++y) for(int x=0;x<13;++x) {
    const uint8_t expected=x>=5 && x<7 && y>=4 && y<6?63:19;
    if(out[y*13+x]!=expected || cpuRoot.cpuRead()[y*17+x]!=expected) return 84;
  }
  gpu.end();
  return 0;
}

static int capture_commands()
{
  using namespace ff_render;
  auto storage=std::make_shared<SurfaceStorage>(13,11,17,Role::gpu);
  GpuBackend backend;
  auto root=SurfaceView(storage);
  const auto before=vd_gl_frame_transfers();
  backend.begin(root,19);
  {
    unsigned palette[256]={};
    for(int i=0;i<3;++i) backend.presentView(root,palette,64,64,{0,0,64,64});
    const auto after=vd_gl_frame_transfers();
    if(after.legacy_uploads!=before.legacy_uploads ||
       after.scene_readbacks!=before.scene_readbacks || after.uploaded_pixels!=before.uploaded_pixels ||
       after.readback_pixels!=before.readback_pixels) return 81;
    ScopedRenderTarget binding(root,backend);
    auto view=root.subview({3,2,7,6}).subview({1,1,3,4});
    Command rect(Operation::rectangle,view);
    rect.area={1,1,2,2}; rect.color=0;
    CpuBackend cpu;
    ScopedRenderTarget::execute(rect,cpu);
    auto pixels=ScopedRenderTarget::capture(view);
    if(pixels.size()!=12) return 57;
    for(int y=0;y<4;++y) for(int x=0;x<3;++x)
      if(pixels[y*3+x]!=(y>=1 && y<3 && x>=1?0:19)) return 58;
    if(!storage->gpuOwned()) return 59;
    rect.color=77; ScopedRenderTarget::execute(rect,cpu);
    if(ScopedRenderTarget::capture(view)[4]!=77 || pixels[4]!=0) return 60;
    const auto after_captures=vd_gl_frame_transfers();
    if(after_captures.scene_readbacks!=before.scene_readbacks+2 ||
       after_captures.readback_pixels!=before.readback_pixels+2*13*11 ||
       after_captures.uploaded_pixels!=before.uploaded_pixels) return 82;
  }
  backend.end();
  if(storage->valid()) return 61;
  bool stale=false;
  try { root.validate(); } catch(const std::logic_error&) { stale=true; }
  if(!stale) return 62;
  auto fresh=SurfaceView(storage);
  backend.begin(fresh,31);
  if(backend.capture()[0]!=31) return 63;
  backend.end();
  return 0;
}

static int run(SDL_Window* window)
{
  using ReadPixels = void (APIENTRY *)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
  using GetError = GLenum (APIENTRY *)(void);
  auto read = reinterpret_cast<ReadPixels>(SDL_GL_GetProcAddress("glReadPixels"));
  auto error = reinterpret_cast<GetError>(SDL_GL_GetProcAddress("glGetError"));
  if (!read || !error) return 1;
  int w=0,h=0;
  vd_gl_drawable_size(window,&w,&h);
  if (w<16 || h<16 || !vd_gl_scene_resize(w,h)) return 2;
  unsigned pal[256]={};
  pal[0]=0xff0000; // covered zero must be red, not transparent
  pal[7]=0x00ff00;
  pal[9]=0x0000ff;
  pal[11]=0xffff00;
  pal[13]=0xff00ff;
  vd_gl_palette(pal);
  // First row: two covered texels (0,7). Second row: skip one, then 9.
  const unsigned char data[]={
    8,0,1,0,0,0,2,0,0,7,
    7,0,1,0,1,0,1,0,9,
    255,255
  };
  ff_gpu::SpriteCache cache(1024,vd_gl_sprite_create,vd_gl_sprite_free);
  unsigned sprite=cache.get(1,1,data,sizeof(data),2,2);
  if (!sprite) return 3;
  // 4 drawable pixels per source texel. Quarter-texel world movement = 1 pixel.
  for (int shift=0;shift<2;++shift) {
    ff_gpu::ViewTransform view{0,0,4,4,0,0};
    auto p=view.project(shift*16384,0);
    if (!vd_gl_scene_begin(11)) return 4;
    if (!vd_gl_scene_sprite(sprite,float(p.x),float(p.y),8,8) ||
        !vd_gl_scene_sprite(sprite,float(p.x)+4,0,8,8)) {
      vd_gl_scene_end(); return 5;
    }
    vd_gl_scene_end();
    std::vector<unsigned char> indices(std::size_t(w)*h);
    if (!vd_gl_scene_read_indices(indices.data(),w,h)) return 14;
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 6;
    std::vector<unsigned char> rgba(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    if (error()!=GL_NO_ERROR) return 7;
    // CPU oracle for ordered coverage, in top-left coordinates.
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned index=11;
      for (int layer=0;layer<2;++layer) {
        int sx=x-shift-layer*4;
        if (sx>=0 && sx<8 && y<8) {
          if (y<4) index=sx<4?0:7;
          else if (sx>=4) index=9;
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      unsigned rgb=(unsigned(rgba[i])<<16)|(unsigned(rgba[i+1])<<8)|rgba[i+2];
      if (indices[std::size_t(y)*w+x]!=index || rgb!=pal[index]) {
        std::cerr<<"pixel mismatch "<<x<<","<<y<<" shift "<<shift<<"\n";
        return 8;
      }
    }
  }
  // Non-commutative LUT exposes reversed source/destination indexing.
  unsigned char lut[65536];
  for (unsigned a=0;a<256;++a)
    for (unsigned b=0;b<256;++b)
      lut[a*256+b]=static_cast<unsigned char>((3*a+5*b)&255);
  unsigned char tool[256];
  for (unsigned i=0;i<256;++i) tool[i]=static_cast<unsigned char>(255-i);
  for (int mode : {1,2,3,5,6}) {
    // Use an injective grayscale palette to detect every index mismatch.
    for (unsigned i=0;i<256;++i) pal[i]=i*0x010101u;
    vd_gl_palette(pal);
    if (!vd_gl_scene_begin(13)) return 9;
    const auto* table=mode==1?nullptr:(mode<=3?tool:lut);
    unsigned size=mode==1?0:(mode<=3?256:65536);
    // Draw twice at displaced positions to verify destination ordering.
    for (int n=0;n<2;++n)
      if (!vd_gl_scene_effect(sprite,float(n*3),float(n*2),8,8,mode,11,table,size)) {
        vd_gl_scene_end(); return 10;
      }
    vd_gl_scene_end();
    std::vector<unsigned char> indices(std::size_t(w)*h);
    if (!vd_gl_scene_read_indices(indices.data(),w,h)) return 15;
    if (!vd_gl_scene_present(w,h,0,0,w,h)) return 11;
    std::vector<unsigned char> pixels(std::size_t(w)*h*4);
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if (error()!=GL_NO_ERROR) return 12;
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
      unsigned d=13;
      for (int n=0;n<2;++n) {
        int sx=x-n*3, sy=y-n*2;
        if (sx>=0 && sy>=0 && sx<8 && sy<8 && (sy<4 || sx>=4)) {
          unsigned src=sy>=4?9:(sx<4?0:7);
          if (mode==1) d=11;
          else if (mode==2) d=tool[src];
          else if (mode==3) d=tool[d];
          else if (mode==5) d=lut[src*256+d];
          else d=lut[d*256+src];
        }
      }
      auto i=4*(std::size_t(h-1-y)*w+x);
      if (indices[std::size_t(y)*w+x]!=d || pixels[i]!=d || pixels[i+1]!=d || pixels[i+2]!=d) {
        std::cerr<<"effect mismatch mode "<<mode<<" at "<<x<<","<<y<<"\n";
        return 13;
      }
    }
  }
  // Odd-width target catches pack-alignment mistakes. Fractional origins avoid
  // exact half-pixel ties; negative origin clips the left and top edges.
  const int fw=17, fh=19;
  if (!vd_gl_scene_resize(fw,fh) || !vd_gl_scene_begin(231)) return 16;
  const unsigned char mirrored[]={9,0,9,1,0,1,7,1};
  unsigned flipped=vd_gl_sprite_create(2,2,mirrored);
  if (!flipped) { vd_gl_scene_end(); return 17; }
  bool drawn=vd_gl_scene_sprite(sprite,-1.75f,-0.75f,7,9) &&
             vd_gl_scene_sprite(flipped,2.25f,3.25f,7,9) &&
             vd_gl_scene_sprite(sprite,13.25f,15.25f,7,9);
  vd_gl_scene_end();
  vd_gl_sprite_free(flipped);
  std::vector<unsigned char> raw(fw*fh);
  if (!drawn || !vd_gl_scene_read_indices(raw.data(),fw,fh)) return 18;
  for (int y=0;y<fh;++y) for (int x=0;x<fw;++x) {
    unsigned expected=231;
    for (int n=0;n<3;++n) {
      const float ox[]={-1.75f,2.25f,13.25f}, oy[]={-0.75f,3.25f,15.25f};
      float u=(x+0.5f-ox[n])/7;
      float v=(y+0.5f-oy[n])/9;
      if (u<0 || v<0 || u>=1 || v>=1) continue;
      int sx=int(u*2), sy=int(v*2);
      if (n==1) sy=1-sy;
      if (sy==0) expected=sx?7:0;
      else if (sx) expected=9;
    }
    if (raw[y*fw+x]!=expected) {
      std::cerr<<"fractional/clip/mirror mismatch "<<x<<","<<y<<"\n";
      return 19;
    }
  }
  // Every (source,destination) pair occurs once: columns are destination,
  // rows are source. Also exercise the 1D LUTs over their complete domain.
  std::vector<unsigned char> ramp(512);
  for (unsigned i=0;i<256;++i) { ramp[2*i]=static_cast<unsigned char>(i); ramp[2*i+1]=1; }
  unsigned columns=vd_gl_sprite_create(256,1,ramp.data());
  unsigned rows=vd_gl_sprite_create(1,256,ramp.data());
  if (!columns || !rows || !vd_gl_scene_resize(256,256)) {
    vd_gl_sprite_free(columns); vd_gl_sprite_free(rows); return 21;
  }
  std::vector<unsigned char> all(65536);
  bool ok=true;
  for (int mode : {2,3,5,6}) {
    const auto* table=mode<=3?tool:lut;
    unsigned size=mode<=3?256:65536;
    ok=vd_gl_scene_begin(0) &&
       !vd_gl_scene_read_indices(all.data(),256,256) &&
       vd_gl_scene_sprite(columns,0,0,256,256) &&
       vd_gl_scene_effect(rows,0,0,256,256,mode,0,table,size);
    vd_gl_scene_end();
    if (!ok || vd_gl_scene_read_indices(all.data(),255,256) ||
        !vd_gl_scene_read_indices(all.data(),256,256)) { ok=false; break; }
    for (unsigned y=0;y<256 && ok;++y) for (unsigned x=0;x<256;++x) {
      unsigned expected=mode==2?tool[y]:mode==3?tool[x]:mode==5?lut[y*256+x]:lut[x*256+y];
      if (all[y*256+x]!=expected) {
        std::cerr<<"exhaustive LUT mismatch mode "<<mode<<" src "<<y<<" dst "<<x
                 <<" expected "<<expected<<" actual "<<unsigned(all[y*256+x])<<"\n";
        ok=false; break;
      }
    }
    if (!ok) break;
  }
  vd_gl_sprite_free(columns); vd_gl_sprite_free(rows);
  if (!ok) return 22;
  {
  // Exhaustive input pairs, rendered into the integer target.
  if (!vd_gl_scene_resize(256,256)) return 14;
  std::vector<unsigned char> src(256*256*2), dst(src.size());
  for (int s=0;s<256;++s) for (int d=0;d<256;++d) {
    auto i=2*(s*256+d);
    src[i]=static_cast<unsigned char>(s); dst[i]=static_cast<unsigned char>(d);
    src[i+1]=dst[i+1]=1;
  }
  unsigned st=vd_gl_sprite_create(256,256,src.data()), dt=vd_gl_sprite_create(256,256,dst.data());
  if (!st || !dt) return 15;
  for (int mode : {0,1,2,3,5,6}) {
    if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(dt,0,0,256,256)) return 16;
    const auto* table=mode<=1?nullptr:(mode<=3?tool:lut);
    if (!vd_gl_scene_effect(st,0,0,256,256,mode,11,table,mode<=1?0:(mode<=3?256:65536))) return 17;
    std::vector<unsigned char> pixels(256*256);
    if (!vd_gl_scene_read_indices(pixels.data(),pixels.size())) return 19;
    vd_gl_scene_end();
    for (int s=0;s<256;++s) for (int d=0;d<256;++d) {
      unsigned expected=mode==0?s:mode==1?11:mode==2?tool[s]:mode==3?tool[d]:mode==5?lut[s*256+d]:lut[d*256+s];
      if (pixels[s*256+d]!=expected) return 20;
    }
  }
  vd_gl_sprite_free(st); vd_gl_sprite_free(dt);
  if (!vd_gl_scene_begin(0) || !vd_gl_scene_clear(11) ||
      !vd_gl_scene_plot(0,0,1,7,true) ||
      !vd_gl_scene_copy(0,0,1,0,4,1,0) ||
      !vd_gl_scene_rectangle(-1,1,3,1,9,nullptr) ||
      !vd_gl_scene_rectangle(0,1,1,1,0,tool) ||
      !vd_gl_scene_copy(0,0,1,0,4,1) ||
      !vd_gl_scene_shcopy(sprite,0,4,2,2,0,0)) return 21;
  vd_gl_scene_end();
  if (!vd_gl_scene_present(256,256,0,0,256,256)) return 22;
  std::vector<unsigned char> out(256*256*4);
  read(0,0,256,256,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
  if (error()!=GL_NO_ERROR) return 23;
  for (int x=0;x<5;++x) if (out[4*(255*256+x)]!=7) return 24;
  if (out[4*(254*256)]!=tool[9] || out[4*(254*256+1)]!=9 ||
      out[4*(254*256+2)]!=11 || out[4*(251*256)]!=7) return 25;
  // Real legacy walker oracle: mixed literal/fill rows, both mirror
  // orders, signed offsets including row crossings, clipped and scaled.
  unsigned char definition[]={
    13,0,2,0,0,0,2,0,3,8,1,0,254,255,9,
    7,0,1,0,0,0,251,255,4,
    255,255
  };
  constexpr int root=16;
  if (!vd_gl_scene_resize(root,root)) return 26;
  std::vector<unsigned char> initial(root*root), covered(root*root*2), actual(root*root);
  for (int i=0;i<root*root;++i) {
    initial[i]=static_cast<unsigned char>(i);
    covered[2*i]=initial[i]; covered[2*i+1]=1;
  }
  unsigned background=vd_gl_sprite_create(root,root,covered.data());
  if (!background) return 27;
  for (int k : {1,2}) for (bool mirror : {false,true})
    for (int offset : {-17,-16,-1,1,16,17})
      for (int x : {-1,3}) {
        int y=3;
        // For clipped-left cases with negative offsets, source still stays
        // within root because y>=3. The legacy pointer arithmetic is valid.
        std::vector<unsigned char> backing(root*root+64);
        auto* base=backing.data()+32;
        std::copy(initial.begin(),initial.end(),base);
        rle={x,y,5*k,2*k,mirror?2:0,x>=0?4:3,definition,
             root,root,root,base};
        auto uses=reinterpret_cast<intptr_t>(base+offset);
        if (k==1) _uniput(4,uses);
        else _uniput_scaled(4,uses,k,2);
        if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(background,0,0,root,root) ||
            !vd_gl_scene_shcopy_rle(definition,sizeof(definition),5,2,x,y,k,mirror,
                                    0,0,root,root,offset) ||
            !vd_gl_scene_read_indices(actual.data(),actual.size())) return 28;
        vd_gl_scene_end();
        if (!std::equal(actual.begin(),actual.end(),base)) {
          std::cerr<<"shcopy mismatch k="<<k<<" mirror="<<mirror<<" offset="<<offset<<" x="<<x<<"\n";
          return 29;
        }
      }
  // Distinct immutable texture and keyed clipping, including zero indices.
  if (!vd_gl_scene_begin(99) ||
      !vd_gl_scene_copy_texture(background,root,root,0,0,-2,1,5,2,3) ||
      !vd_gl_scene_read_indices(actual.data(),actual.size())) return 30;
  vd_gl_scene_end();
  for (int yy=0;yy<root;++yy) for (int xx=0;xx<root;++xx) {
    unsigned char expected=99;
    if (yy>=1 && yy<3 && xx<3) {
      unsigned char s=initial[(yy-1)*root+xx+2];
      if (s!=3) expected=s;
    }
    if (actual[yy*root+xx]!=expected) return 31;
  }
  // Same-root copy reference follows Screen::copy's exact row/pixel order.
  for (int key : {-1,0,17}) for (int dx : {-2,0,1,5}) for (int dy : {-2,0,1,5}) {
    int sx=3,sy=3,x=3+dx,y=3+dy,w=5,h=4;
    auto expected=initial;
    if (dx || dy) for (int j=0;j<h;++j) {
      if (key==-1) {
        std::memmove(expected.data()+(y+j)*root+x,expected.data()+(sy+j)*root+sx,w);
      } else for (int i=0;i<w;++i) {
        unsigned char s=expected[(sy+j)*root+sx+i];
        if (s!=key) expected[(y+j)*root+x+i]=s;
      }
    }
    if (!vd_gl_scene_begin(0) || !vd_gl_scene_sprite(background,0,0,root,root) ||
        !vd_gl_scene_copy(sx,sy,x,y,w,h,key) ||
        !vd_gl_scene_read_indices(actual.data(),actual.size())) return 32;
    vd_gl_scene_end();
    if (actual!=expected) return 33;
  }
  vd_gl_sprite_free(background);
  }
  return 0;
}
// Pixel parity and ordered batching with overlap, clipping and fractional geometry.
static int tiled_sprite_parity()
{
  using namespace ff_render;
  constexpr int w=69,h=67;
  const unsigned char def[]={8,0,1,0,0,0,2,0,17,93,
                             7,0,1,0,1,0,1,0,121,255,255};
  unsigned char small[256]; std::vector<unsigned char> large(65536);
  for(unsigned i=0;i<256;++i) small[i]=static_cast<unsigned char>(i*7+31);
  for(unsigned s=0;s<256;++s) for(unsigned d=0;d<256;++d)
    large[s*256+d]=static_cast<unsigned char>(s*3+d*5+13);
  LutState smallState,largeState;
  auto l=smallState.view(small,256), table=largeState.view(large.data(),large.size());
  if(!vd_gl_scene_resize(w,h)) return 1;
  struct Draw { int mode; double x,y,w,h; int cx,cy,cw,ch; };
  const Draw draws[]={{0,1.5,2.5,65,60,0,0,w,h},
                      {3,20,11,45,43,0,0,w,h},
                      {1,25,48.5,29,-27,0,0,w,h},
                      {2,29.5,16.5,39,45,31,2,35,63},
                      {5,28,12,39,52,0,0,w,h},
                      {6,10,9,47,45,3,7,60,58},
                      {3,31,29,37,35,0,0,w,h}};
  const auto texture=vd_gl_asset_texture(0x7fff1000,1,def,sizeof(def),2,2);
  if(!texture) return 2;
  std::vector<unsigned char> expected(w*h), actual(w*h);
  const bool was=vd_gl_tiled_enabled();
  auto run=[&](bool tiled,unsigned char* out,size_t first,size_t last) {
    vd_gl_set_tiled(tiled);
    if(!vd_gl_scene_begin(37)) return false;
    bool ok=true;
    for(size_t i=first;i<last;++i) {
      const auto& d=draws[i];
      auto lut=d.mode<=1?LutHandle{}:d.mode<=3?l:table;
      if(tiled) ok=vd_gl_tile_sprite(0x7fff1000,1,def,sizeof(def),2,2,
        d.x,d.y,d.w,d.h,d.mode,11,d.cx,d.cy,d.cw,d.ch,lut)!=0;
      else ok=vd_gl_scene_effect_clipped(texture,d.x,d.y,d.w,d.h,d.mode,11,
        lut?lut->bytes.data():nullptr,lut?unsigned(lut->bytes.size()):0,
        d.cx,d.cy,d.cw,d.ch,lut)!=0;
      if(!ok) break;
    }
    // A nonlocal copy is a barrier and must see the queued results.
    if(ok) ok=vd_gl_scene_copy_snapshot(0,0,3,4,8,7)!=0;
    vd_gl_scene_end();
    return ok && vd_gl_scene_read_indices(out,w,h);
  };
  constexpr size_t count=sizeof(draws)/sizeof(draws[0]);
  auto compare=[&](size_t first,size_t last,bool /*dependent*/) {
    const bool immediate=run(false,expected.data(),first,last);
    const auto before=vd_gl_performance();
    const bool tiled=run(true,actual.data(),first,last);
    const auto after=vd_gl_performance();
    // The known initial index removes the tile snapshot; only the immediate copy snapshots.
    return immediate && tiled && expected==actual &&
      after.tile_batches-before.tile_batches==1 &&
      after.tile_sprites-before.tile_sprites==last-first &&
      after.scratch_copies-before.scratch_copies==1u;
  };
  // Mixed, opaque-only (no initial destination), and dependent-only
  // (initial destination required), all with uncovered pixels.
  const bool ok=compare(0,count,true) && compare(0,1,false) &&
                compare(4,count,true);
  vd_gl_set_tiled(was);
  if(!ok) {
    std::cerr<<"tiled sprite parity or batching failed: "<<vd_gl_scene_error()<<"\n";
    return 3;
  }
  return 0;
}

static int tiled_atlas_lru()
{
  constexpr int w=12,h=2,side=2048;
  const bool was=vd_gl_tiled_enabled();
  vd_gl_set_tiled(true);
  if(!vd_gl_scene_resize(w,h)) return 1;
  std::vector<std::vector<unsigned char>> defs(11);
  std::vector<VdGlAtlasSource> sources;
  for(int i=0;i<11;++i) {
    auto& d=defs[i];
    for(int y=0;y<side;++y) {
      // One fill run of 2048 pixels (negative signed count).
      const unsigned char row[]={7,0,1,0,0,0,0,248,
                                static_cast<unsigned char>(i+1)};
      d.insert(d.end(),row,row+sizeof(row));
    }
    d.push_back(255); d.push_back(255);
    sources.push_back({uint64_t(0x7fff2000+i),1,d.data(),d.size(),side,side});
  }
  if(!vd_gl_atlas_available()) return 2;
  vd_gl_prepare_atlas(sources.data(),10);
  const auto before=vd_gl_performance();
  if(!vd_gl_scene_begin(0)) return 3;
  // Copy prefix IDs can exceed the layer count; non-atlas commands must not pin pages.
  for(int i=0;i<12;++i)
    if(!vd_gl_tile_rectangle(i,1,1,1,unsigned(20+i),{})) return 7;
  if(!vd_gl_tile_copy(0,1,11,1,1,1,-1,true)) return 8;
  for(int i=0;i<11;++i) {
    const auto& s=sources[i];
    if(!vd_gl_tile_sprite(s.id,s.revision,s.bytes,s.size,s.w,s.h,
                         i,0,1,1,0,0,0,0,w,h,{})) {
      vd_gl_scene_end(); return 4;
    }
  }
  vd_gl_scene_end();
  const auto after=vd_gl_performance();
  unsigned char actual[w*h]={};
  bool ok=vd_gl_scene_read_indices(actual,w,h)!=0;
  for(int i=0;i<11;++i) ok=ok && actual[i]==i+1;
  ok=ok && actual[11]==0 && actual[w+11]==20 &&
    after.atlas_page_evictions-before.atlas_page_evictions==1 &&
    after.atlas_eviction_flushes-before.atlas_eviction_flushes==1 &&
    after.atlas_late_uploads-before.atlas_late_uploads==1;
  // Reload the evicted page with no pending references, then verify its
  // new pixels without requiring a second eviction-induced flush.
  if(!vd_gl_scene_begin(0)) return 5;
  const auto& s=sources[0];
  const bool drawn=vd_gl_tile_sprite(s.id,s.revision,s.bytes,s.size,s.w,s.h,
                                  0,0,1,1,0,0,0,0,w,h,{})!=0;
  vd_gl_scene_end();
  const auto reloaded=vd_gl_performance();
  ok=ok && drawn && vd_gl_scene_read_indices(actual,w,h) && actual[0]==1 &&
    reloaded.atlas_page_evictions-after.atlas_page_evictions==1 &&
    reloaded.atlas_eviction_flushes==after.atlas_eviction_flushes;
  // Leave the atlas empty for the remaining regression tests.
  vd_gl_prepare_atlas(nullptr,0);
  vd_gl_set_tiled(was);
  return ok?0:6;
}

static int tiled_sampled_parity()
{
  using namespace ff_render;
  constexpr int w=69,h=67;
  const unsigned char def[]={8,0,1,0,0,0,2,0,17,93,
                             7,0,1,0,1,0,1,0,121,255,255};
  unsigned char small[256]; std::vector<unsigned char> large(65536);
  for(unsigned i=0;i<256;++i) small[i]=static_cast<unsigned char>(i*7+31);
  for(unsigned s=0;s<256;++s) for(unsigned d=0;d<256;++d)
    large[s*256+d]=static_cast<unsigned char>(s*3+d*5+13);
  LutState state,largeState;
  auto l=state.view(small,256), table=largeState.view(large.data(),large.size());
  if(!vd_gl_scene_resize(w,h)) return 1;
  auto texture=vd_gl_asset_texture(0x7fff1001,1,def,sizeof(def),2,2);
  if(!texture) return 2;
  const bool was=vd_gl_tiled_enabled();
  std::vector<unsigned char> expected(w*h),actual(w*h);
  auto run=[&](bool tiled,unsigned char* out,int repeats) {
    vd_gl_set_tiled(tiled);
    if(!vd_gl_scene_begin(37)) return false;
    bool ok=true;
    // Seed a source outside the later destination region using an immediate
    // rectangle; this tests the snapshot footprint and top-left conversion.
    ok=ok && vd_gl_scene_rectangle(68,66,1,1,91,nullptr);
    auto sample=[&](int x,int y,int ww,int hh,int sx,int sy) {
      ok=ok && (tiled?vd_gl_tile_sampled_effect(x,y,ww,hh,sx,sy,l):
                       vd_gl_scene_sampled_effect(x,y,ww,hh,sx,sy,l->bytes.data(),l));
    };
    auto sprite=[&](int mode,double x,double y,double ww,double hh) {
      auto lut=mode<=1?LutHandle{}:mode<=3?l:table;
      ok=ok && (tiled?vd_gl_tile_sprite(0x7fff1001,1,def,sizeof(def),2,2,
                   x,y,ww,hh,mode,19,0,0,w,h,lut):
                 vd_gl_scene_effect_clipped(texture,x,y,ww,hh,mode,19,
                   lut?lut->bytes.data():nullptr,lut?unsigned(lut->bytes.size()):0,
                   0,0,w,h,lut));
    };
    // Parentless sample outside destination; nested, cross-tile samples,
    // a source overwritten by ordinary commands, and the same-pixel fast path.
    sample(1,1,3,3,68,66);
    sprite(0,29.5,29.5,16,16);
    sample(30,30,4,4,32,32);
    sprite(3,30,30,4,4);
    sample(5,5,4,4,31,31);
    sprite(5,5,5,5,5);
    sample(63,1,2,2,6,6);
    sprite(1,63,1,2,2);
    sample(31,31,2,2,63,1);
    sample(8,8,1,1,8,8);
    // Repeated same-pixel updates deliberately exceed the bounded chain.
    for(int i=0;i<repeats;++i) sample(31,31,2,2,31,31);
    vd_gl_scene_end();
    return ok && vd_gl_scene_read_indices(out,w,h);
  };
  auto compare=[&](int repeats,unsigned batches) {
    const bool immediate=run(false,expected.data(),repeats);
    const auto before=vd_gl_performance();
    const bool tiled=run(true,actual.data(),repeats);
    const auto after=vd_gl_performance();
    return immediate && tiled && expected==actual &&
      after.tile_batches-before.tile_batches==batches &&
      after.scratch_copies-before.scratch_copies==batches;
  };
  const bool ok=compare(0,1) && compare(40,3);
  vd_gl_set_tiled(was);
  if(!ok) { std::cerr<<"tiled sampled parity or batching failed: "<<vd_gl_scene_error()<<"\n"; return 3; }
  return 0;
}

static int universal_tile_frame()
{
  using namespace ff_render;
  constexpr int w=69,h=67;
  if(!vd_gl_scene_resize(w,h)) return 1;
  const bool was=vd_gl_tiled_enabled();
  unsigned char lutBytes[256]; unsigned palette[256];
  for(unsigned i=0;i<256;++i) {
    lutBytes[i]=static_cast<unsigned char>(i*7+31);
    palette[i]=0xff000000u|i*0x010101u;
  }
  LutState state; auto lut=state.view(lutBytes,256);
  const unsigned char glyph[]={0,1,0,0,0,1,0,1};
  const unsigned char external[]={5,1,0,1,7,1,9,1};
  const unsigned char def[]={8,0,1,0,0,0,2,0,17,93,
                             7,0,1,0,1,0,1,0,121,255,255};
  auto glyphTexture=vd_gl_sprite_create(2,2,glyph);
  auto copyTexture=vd_gl_sprite_create(2,2,external);
  auto sprite=vd_gl_asset_texture(0x7fff1002,1,def,sizeof(def),2,2);
  if(!glyphTexture||!copyTexture||!sprite) return 2;
  std::vector<unsigned char> expected(w*h),actual(w*h);
  auto run=[&](bool tiled,unsigned char* out) {
    vd_gl_set_tiled(tiled);
    if(!vd_gl_scene_begin(37)) return false;
    // The previous frame really contains nonzero pixels. The gameplay hook
    // must discard that seed (and queued acquisition strips) without a draw.
    vd_gl_scene_end();
    if(!vd_gl_scene_begin_seeded()) return false;
    const auto before=vd_gl_performance();
    if(tiled) {
      if(!vd_gl_tile_rectangle(0,0,1,h,0,{})) return false;
      vd_gl_scene_begin_full_frame();
    } else {
      vd_gl_scene_begin_full_frame(); // no-op in the reference renderer
      if(!vd_gl_scene_clear(0)) return false;
    }
    auto rect=[&](int x,int y,int ww,int hh,unsigned col,LutHandle l={}) {
      return tiled?vd_gl_tile_rectangle(x,y,ww,hh,col,l):
        vd_gl_scene_rectangle(x,y,ww,hh,col,l?l->bytes.data():nullptr,l);
    };
    bool ok=rect(1,1,40,40,91) &&
      (tiled?vd_gl_tile_sprite(0x7fff1002,1,def,sizeof(def),2,2,9.5,10.5,29,25,0,0,0,0,w,h,{}):
             vd_gl_scene_effect_clipped(sprite,9.5,10.5,29,25,0,0,nullptr,0,0,0,w,h)) &&
      rect(14,15,20,20,0,lut) &&
      (tiled?vd_gl_tile_pixels(glyph,sizeof(glyph),2,2,13,14,10,10,1,129,0,0,w,h):
             vd_gl_scene_effect_clipped(glyphTexture,13,14,10,10,1,129,nullptr,0,0,0,w,h)) &&
      (tiled?vd_gl_tile_pixels(external,sizeof(external),2,2,18,18,8,8,10,0,0,0,w,h):
             vd_gl_scene_copy_scaled(copyTexture,18,18,8,8,0,0,w,h,0)) &&
      (tiled?vd_gl_tile_sampled_effect(45,45,5,5,19,19,lut):
             vd_gl_scene_sampled_effect(45,45,5,5,19,19,lut->bytes.data(),lut)) &&
      (tiled?vd_gl_tile_copy(12,12,16,16,18,18,-1,true):
             vd_gl_scene_copy_snapshot(12,12,16,16,18,18,-1)) &&
      (tiled?vd_gl_tile_copy(16,16,16,17,18,18,-1,false):
             vd_gl_scene_copy(16,16,16,17,18,18,-1)) &&
      // Ordered SHCOPY propagates the original left source through the span.
      vd_gl_scene_shcopy_spans(def,sizeof(def),2,2,20,18,10,10,false,0,0,w,h,-1,0) &&
      (tiled?vd_gl_tile_sampled_effect(50,50,5,5,22,18,lut):
             vd_gl_scene_sampled_effect(50,50,5,5,22,18,lut->bytes.data(),lut));
    vd_gl_scene_end();
    const auto after=vd_gl_performance();
    if(tiled && (after.scene_draws-before.scene_draws!=1 ||
                 after.tile_batches-before.tile_batches!=1 ||
                 after.scratch_copies-before.scratch_copies!=0)) return false;
    if(!ok || !vd_gl_scene_read_indices(out,w,h)) return false;
    vd_gl_palette(palette);
    if(!vd_gl_scene_present(256,256,0,0,256,256)) return false;
    return !tiled || vd_gl_performance().present_draws-before.present_draws==1;
  };
  const bool ok=run(false,expected.data()) && run(true,actual.data()) && expected==actual;
  vd_gl_set_tiled(was);
  vd_gl_sprite_free(glyphTexture); vd_gl_sprite_free(copyTexture);
  vd_gl_asset_invalidate(0x7fff1002,1);
  return ok?0:3;
}

// Recreate the entire context, not just its framebuffer. A surviving
// backend and its old views must not take over the surface in the new context.
static int context_recreation(SDL_Window* window)
{
  using namespace ff_render;
  const unsigned char def[]={7,0,1,0,0,0,1,0,17,255,255};
  for(int cycle=0;cycle<3;++cycle) {
    auto old=std::make_shared<SurfaceStorage>(7,5,7,Role::gpu);
    GpuBackend backend;
    backend.begin(SurfaceView(old),29);
    const auto stale=SurfaceView(old);
    const auto generation=vd_gl_scene_generation();
    auto texture=vd_gl_asset_texture(0x7ffff000,1,def,sizeof(def),1,1);
    if(!texture || !vd_gl_scene_sprite(texture,0,0,1,1)) return 101;
    if(cycle%2) vd_gl_quit_lost();
    else vd_gl_quit();
    if(vd_gl_scene_active() || vd_gl_scene_generation()==generation) return 192;
    // Repeated lost-context teardown is harmless.
    vd_gl_quit_lost();
    const char* reason=nullptr;
    if(!vd_gl_init(window,&reason)) {
      std::cerr<<(reason?reason:"context recreation failed")<<"\n";
      return 102;
    }
    if(vd_gl_scene_generation()==generation || vd_gl_scene_active()) return 103;
    try { backend.capture(); return 104; } catch(const std::logic_error&) {}
    if(old->valid()) return 105;
    try { stale.validate(); return 106; } catch(const std::logic_error&) {}
    auto fresh=std::make_shared<SurfaceStorage>(9,7,9,Role::gpu);
    backend.begin(SurfaceView(fresh),31);
    const unsigned char next[]={7,0,1,0,0,0,1,0,42,255,255};
    texture=vd_gl_asset_texture(0x7ffff000,1,next,sizeof(next),1,1);
    if(!texture || !vd_gl_scene_sprite(texture,0,0,1,1)) return 107;
    const auto raw=backend.capture();
    if(raw.size()!=63 || raw[0]!=42 ||
       !std::all_of(raw.begin()+1,raw.end(),[](unsigned char v){return v==31;})) return 108;
    backend.end();
    vd_gl_asset_invalidate(0x7ffff000,1);
  }
  return 0;
}

static int persistent_lut_commands()
{
  using namespace ff_render;
  std::vector<unsigned char> a(256),b(256),large(65536);
  for(unsigned i=0;i<256;++i) {
    a[i]=static_cast<unsigned char>(i+1);
    b[i]=static_cast<unsigned char>(i+3);
    for(unsigned j=0;j<256;++j)
      large[i*256+j]=static_cast<unsigned char>(3*i+5*j);
  }
  LutState sa,sb,sl;
  auto av=sa.view(a.data(),a.size()), bv=sb.view(b.data(),b.size()),
       lv=sl.view(large.data(),large.size());
  if(!vd_gl_scene_resize(8,8) || !vd_gl_scene_begin(10)) return 1;
  const auto before=vd_gl_performance();
  const unsigned char pixel[]={7,1};
  const unsigned sprite=vd_gl_sprite_create(1,1,pixel);
  if(!sprite) { vd_gl_scene_end(); return 2; }
  bool ok=vd_gl_scene_rectangle(0,0,1,1,0,av->bytes.data(),av) &&
    vd_gl_scene_rectangle(0,0,1,1,0,bv->bytes.data(),bv) &&
    vd_gl_scene_rectangle(0,0,1,1,0,av->bytes.data(),av) &&
    vd_gl_scene_sampled_effect(1,0,1,1,0,0,av->bytes.data(),av) &&
    vd_gl_scene_effect(sprite,2,0,1,1,2,0,av->bytes.data(),256,av) &&
    vd_gl_scene_effect(sprite,3,0,1,1,5,0,lv->bytes.data(),65536,lv) &&
    vd_gl_scene_effect(sprite,3,0,1,1,6,0,lv->bytes.data(),65536,lv);
  sa.changed();
  for(unsigned i=0;i<256;++i) a[i]=static_cast<unsigned char>(i+2);
  auto av2=sa.view(a.data(),a.size());
  ok=ok && vd_gl_scene_rectangle(0,0,1,1,0,av2->bytes.data(),av2);
  vd_gl_scene_end();
  vd_gl_sprite_free(sprite);
  if(!ok) return 3;
  std::vector<unsigned char> indices(64);
  if(!vd_gl_scene_read_indices(indices.data(),8,8) ||
     indices[0]!=17 || indices[1]!=16 || indices[2]!=8 || indices[3]!=248) return 4;
  auto after=vd_gl_performance();
  if(after.lut_uploads-before.lut_uploads!=4 ||
     after.lut_uploaded_bytes-before.lut_uploaded_bytes!=65536+3*256 ||
     after.lut_cache_hits-before.lut_cache_hits!=4) return 5;
  if(!vd_gl_scene_resize(9,8) || !vd_gl_scene_begin(10)) return 6;
  ok=vd_gl_scene_rectangle(0,0,1,1,0,av2->bytes.data(),av2) &&
     vd_gl_scene_rectangle(1,0,1,1,0,bv->bytes.data(),bv);
  vd_gl_scene_end();
  if(!ok || vd_gl_performance().lut_uploads!=after.lut_uploads) return 7;
  indices.resize(72);
  if(!vd_gl_scene_read_indices(indices.data(),9,8) || indices[0]!=12 || indices[1]!=13) return 8;
  return 0;
}

// Exercise the actual RGB path, not merely the command representation.
// The two copies of each artwork type must be identical. Palette changes
// are ordering barriers and revision changes must not reuse stale texels.
static int rgb_immediate_payload_commands()
{
  using namespace ff_render;
  if(!vd_gl_rgb_enabled()) return 1;
  unsigned variants[10*256];
  for(int p=0;p<10;++p) for(int i=0;i<256;++i) {
    const unsigned v=unsigned(std::min(252,i+64*p));
    variants[p*256+i]=0xff000000u|v*0x010101u;
  }
  char gamma[64]; for(int i=0;i<64;++i) gamma[i]=char(i);
  vd_gl_rgb_gamma(gamma);
  vd_gl_rgb_palette(variants,0);
  constexpr int w=12,h=8;
  auto logical=std::make_shared<SurfaceStorage>(w,h,w,Role::cpu);
  auto drawable=std::make_shared<SurfaceStorage>(w,h,w,Role::gpu);
  const SurfaceView l(logical),d(drawable);
  GpuBackend backend; backend.begin(d,11);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(w,h,0,0,w,h,w,h,viewport)) return 2;
  unsigned char def[]={8,0,1,0,0,0,2,0,0,7,7,0,1,0,1,0,1,0,9,255,255};
  Command sprite(Operation::sprite,l);
  sprite.asset=0x6fff9000; sprite.revision=1; sprite.artworkType=0x100;
  sprite.rows=2; sprite.area={1,1,2,2};
  sprite.borrowedDefinition=def; sprite.borrowedDefinitionSize=sizeof(def);
  Command out(Operation::rectangle,d);
  if(!project_legacy_command(sprite,d,viewport,w,h,out) ||
     out.definitionData()!=def || out.definitionSize()!=sizeof(def) || !out.definition.empty()) return 3;
  backend.execute(out);
  sprite.borrowedDefinition=nullptr; sprite.borrowedDefinitionSize=0;
  sprite.definition.assign(def,def+sizeof(def));
  sprite.area.x=4;
  if(!project_legacy_command(sprite,d,viewport,w,h,out)) return 4;
  backend.execute(out);
  // Change palette with pending instances: queued draws must retain palette 0.
  vd_gl_rgb_palette(variants,1);
  // Change source bytes with a new revision. Both old and new artwork must
  // survive until the pending GPU commands have consumed their atlas regions.
  def[9]=19;
  sprite.definition.clear();
  sprite.borrowedDefinition=def; sprite.borrowedDefinitionSize=sizeof(def);
  sprite.revision=2; sprite.area.x=7;
  if(!project_legacy_command(sprite,d,viewport,w,h,out)) return 5;
  backend.execute(out);
  def[9]=33; // No queued command may retain this immediate-use memory.
  const unsigned char glyphPixels[]={0,1,0,0,0,0,0,1};
  Command glyph(Operation::glyph,l);
  glyph.area={1,4,2,2}; glyph.color=22;
  glyph.packedGlyph=glyphPixels; glyph.packedGlyphSize=sizeof(glyphPixels);
  if(!project_legacy_command(glyph,d,viewport,w,h,out) ||
     out.packedGlyph!=glyphPixels || !out.coverage.empty()) return 6;
  backend.execute(out);
  glyph.packedGlyph=nullptr; glyph.packedGlyphSize=0;
  glyph.coverage={1,0,0,1}; glyph.area.x=4;
  if(!project_legacy_command(glyph,d,viewport,w,h,out)) return 7;
  backend.execute(out);
  backend.end();
  unsigned actual[w*h];
  if(!vd_gl_rgb_capture(actual,w,h)) return 8;
  unsigned expected[w*h]; std::fill(expected,expected+w*h,variants[11]);
  for(int x:{1,4}) {
    expected[w+x]=variants[0]; expected[w+x+1]=variants[7];
    expected[2*w+x+1]=variants[9];
    expected[4*w+x]=expected[5*w+x+1]=variants[256+22];
  }
  expected[w+7]=variants[256]; expected[w+8]=variants[256+19];
  expected[2*w+8]=variants[256+9];
  if(!std::equal(actual,actual+w*h,expected)) {
    for(int i=0;i<w*h;++i) if(actual[i]!=expected[i])
      std::cerr<<"RGB immediate pixel "<<i<<" expected "<<expected[i]<<" got "<<actual[i]<<"\n";
    return 9;
  }
  return 0;
}

// Real RGB A/B pixel parity: identical artwork, original geometry, clipping,
// blending and revision changes, with sparse raster bounds toggled only.
static int rgb_sparse_commands() {
  using namespace ff_render;
  constexpr int w=160,h=120,aw=128,ah=96;
  unsigned variants[10*256];
  for(int p=0;p<10;++p) for(int i=0;i<256;++i)
    variants[p*256+i]=0xff000000u|unsigned(std::min(i,252))*0x010101u;
  vd_gl_rgb_palette(variants,0);
  auto artwork=[](int pattern) {
    std::vector<unsigned char> bytes;
    auto word=[&](unsigned n){bytes.push_back(n&255);bytes.push_back(n>>8);};
    for(int y=0;y<ah;++y) {
      const bool first=y>=8&&y<16, second=y>=78&&y<86;
      if(pattern==2||(!first&&!second)) {word(0);continue;}
      word(7);word(1);
      word(first?(pattern?23:6):112);word(65536-8);
      bytes.push_back(first?0:170); // covered zero must not be discarded
    }
    word(65535);return bytes;
  };
  auto rle=artwork(0),revised=artwork(1),empty=artwork(2);
  const uint64_t id=0x6fff9100;
  if(!vd_gl_scene_resize(w,h)) return 31;
  std::vector<unsigned> reference(w*h),actual(w*h);
  for(int pass=0;pass<2;++pass) {
    vd_gl_set_rgb_sparse(pass!=0);
    VdGlAtlasSource preload{id,1,rle.data(),rle.size(),aw,ah};
    vd_gl_prepare_atlas(&preload,1);
    if(!vd_gl_scene_begin(40)) return 32;
    auto draw=[&](uint64_t asset,uint64_t rev,const std::vector<unsigned char>& bytes,
                  double x,double y,double sw,double sh,int mode,unsigned ink,
                  int cx,int cy,int cw,int ch,RgbEffect effect={}) {
      return vd_gl_tile_sprite(asset,rev,bytes.data(),bytes.size(),aw,ah,
                               x,y,sw,sh,mode,ink,cx,cy,cw,ch,{},effect)!=0;
    };
    RgbEffect alpha{RgbEffectKind::transparency,0.66f};
    RgbEffect light{RgbEffectKind::brightness,2.0f};
    RgbEffect shadow{RgbEffectKind::brightness,-0.5f};
    if(!draw(id,1,rle,0,0,aw,ah,0,0,0,0,w,h) ||
       !draw(id,1,rle,0.5,ah+0.5,aw,-ah,5,0,1,1,w-2,h-2,alpha) ||
       !draw(id,1,rle,-3.5,2.5,aw,ah,3,0,3,4,w-8,h-8,shadow) ||
       !draw(id,1,rle,4.5,3.5,aw,ah,3,0,0,0,w,h,light) ||
       !draw(id,1,rle,-7.25,-3.25,aw*1.5,ah*1.5,1,60,0,0,w,h) ||
       !draw(id,1,rle,3.125,7.25,aw+0.375,ah+0.125,0,0,0,0,w,h) ||
       !draw(id,1,rle,0,0,aw,ah,0,0,40,40,10,10) ||
       !draw(id+6,1,empty,0,0,aw,ah,0,0,0,0,w,h) ||
       !draw(id,2,revised,10,15,aw,ah,0,0,0,0,w,h)) return 33;
    // Color-keyed raw copies ignore the RLE coverage byte. No sparse culling
    // may be applied to this path (index 0 is the key, 77 must remain visible).
    const unsigned char raw[]={0,0,77,0};
    if(!vd_gl_tile_pixels(raw,sizeof(raw),2,1,151,115,2,1,10,0,0,0,w,h)) return 34;
    vd_gl_scene_end();
    auto& out=pass?actual:reference;
    if(!vd_gl_rgb_capture(out.data(),w,h)) return 35;
  }
  vd_gl_set_rgb_sparse(true);
  if(reference!=actual) {
    for(size_t i=0;i<reference.size();++i) if(reference[i]!=actual[i]) {
      std::cerr<<"RGB sparse parity mismatch at "<<i<<"\n"; break;
    }
    return 36;
  }
  if(actual[115*w+152]!=variants[77]||actual[115*w+151]!=variants[40]||
     std::all_of(actual.begin(),actual.end(),[&](unsigned v){return v==variants[40];})) return 37;
  return 0;
}

// Compare the real RGB presentation against a CPU implementation of the
// two-stage nearest-enlargement then bilinear fit, including gamma and bars.
static int rgb_sharp_presentation() {
  using ReadPixels=void (APIENTRY *)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
  using GetError=GLenum (APIENTRY *)(void);
  auto read=reinterpret_cast<ReadPixels>(SDL_GL_GetProcAddress("glReadPixels"));
  auto error=reinterpret_cast<GetError>(SDL_GL_GetProcAddress("glGetError"));
  if(!read||!error) return 40;
  constexpr int sw=2,sh=2,out=16,ox=2,oy=3;
  unsigned variants[10*256]={};
  const unsigned colors[]={0xff1040c0u,0xffd02030u,0xff408010u,0xffe0c080u};
  for(int p=0;p<10;++p) for(int i=0;i<4;++i) variants[p*256+i]=colors[i];
  vd_gl_rgb_palette(variants,0);
  if(!vd_gl_scene_resize(sw,sh)||!vd_gl_scene_begin(0)) return 41;
  for(int y=0;y<sh;++y) for(int x=0;x<sw;++x)
    if(!vd_gl_tile_rectangle(x,y,1,1,unsigned(y*sw+x),{})) return 42;
  vd_gl_scene_end();
  const int sizes[][2]={{5,7},{6,6},{6,5},{5,6},{3,3},{2,2},{5,7}};
  // Return to neutral gamma as well, exercising the source switch in both directions.
  for(int pass=0;pass<3;++pass){
    const int gamma=pass==1?1:0;
    char curve[64];
    for(int i=0;i<64;++i) curve[i]=char(gamma ? i*i/63 : i);
    vd_gl_rgb_gamma(curve);
    unsigned source[sw*sh];
    if(!vd_gl_rgb_capture(source,sw,sh)) return 43;
    if(!gamma && !std::equal(source,source+sw*sh,colors)) return 48;
    for(const auto& size:sizes){
      const int w=size[0],h=size[1];
      auto before=vd_gl_performance().present_draws;
      if(!vd_gl_scene_present(out,out,ox,oy,w,h)) return 44;
      if(vd_gl_performance().present_draws-before!=unsigned(1+gamma)) return 45;
      unsigned char pixels[out*out*4];
      read(0,0,out,out,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
      if(error()!=GL_NO_ERROR) return 46;
      // The reference explicitly samples adjacent texels of the hypothetical
      // integer-enlarged image; it does not duplicate the GLSL UV transform.
      auto axis=[](int pos,int dst,int src,int& a,int& b,double& t){
        if(dst<=src||dst%src==0){
          a=b=std::min(src-1,int((pos+0.5)*src/dst)); t=0; return;
        }
        const int k=1+(dst-1)/src;
        double q=(pos+0.5)*src*k/dst-0.5;
        int j=int(std::floor(q));
        t=q-j;
        a=std::clamp(j,0,src*k-1)/k;
        b=std::clamp(j+1,0,src*k-1)/k;
      };
      for(int y=0;y<out;++y) for(int x=0;x<out;++x){
        const auto* actual=pixels+4*((out-1-y)*out+x);
        for(int ch=0;ch<3;++ch){
          double expected=0;
          if(x>=ox&&x<ox+w&&y>=oy&&y<oy+h){
            int a,b,c,d; double tx,ty;
            axis(x-ox,w,sw,a,b,tx); axis(y-oy,h,sh,c,d,ty);
            auto value=[&](int sx,int sy){return double((source[sy*sw+sx]>>(16-8*ch))&255u);};
            expected=(value(a,c)*(1-tx)+value(b,c)*tx)*(1-ty)
                    +(value(a,d)*(1-tx)+value(b,d)*tx)*ty;
          }
          // Permit the implementation's fixed-point hardware filter rounding.
          if(std::abs(double(actual[ch])-expected)>2.0){
            std::cerr<<"RGB sharp mismatch "<<x<<","<<y<<" channel "<<ch
                     <<" expected "<<expected<<" got "<<int(actual[ch])<<"\n";
            return 47;
          }
        }
      }
    }
  }
  char neutral[64]; for(int i=0;i<64;++i) neutral[i]=char(i);
  vd_gl_rgb_gamma(neutral);
  return 0;
}

int main(int argc, char** argv)
{
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO)!=0) { std::cerr<<SDL_GetError()<<"\n"; return 1; }
  vd_gl_attributes();
  bool es=false, require_hardware=false, rgb=false;
  for (int i=1;i<argc;++i) {
    if (std::strcmp(argv[i],"--gles")==0) es=true;
    else if (std::strcmp(argv[i],"--require-hardware")==0) require_hardware=true;
    else if (std::strcmp(argv[i],"--rgb")==0) rgb=true;
    else { std::cerr<<"Unknown argument: "<<argv[i]<<"\n"; SDL_Quit(); return 23; }
  }
  SDL_setenv("FF_RENDERER",rgb?"rgb":"indexed",1);
  // The final RGB oracle requires an 8-bit default framebuffer, not RGB565.
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);
  if (es) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,0);
  }
  SDL_Window* window=SDL_CreateWindow("GPU integration",SDL_WINDOWPOS_UNDEFINED,
      SDL_WINDOWPOS_UNDEFINED,256,256,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
  const char* reason=nullptr;
  int result=1;
  if (window && vd_gl_init(window,&reason)) {
    std::cout<<vd_gl_info()<<"\n";
    const bool actual_es=std::strstr(vd_gl_info(),"OpenGL ES")!=nullptr;
    std::string driver=vd_gl_info();
    for (char& ch : driver) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    bool software=false;
    for (const char* name : {"llvmpipe","softpipe","swrast","swiftshader","software","basic render"})
      if (driver.find(name)!=std::string::npos) software=true;
    if (software) std::cerr<<"Software GL implementation; not drawable GPU verification\n";
    result=actual_es!=es ? 20 : (require_hardware && software ? 24 :
      (rgb ? rgb_immediate_payload_commands() : run(window)));
    if(rgb && !result) { result=rgb_sparse_commands(); if(result) std::cerr<<"rgb_sparse_commands failed: "<<result<<"\n"; }
    if(rgb && !result) { result=rgb_sharp_presentation(); if(result) std::cerr<<"rgb_sharp_presentation failed: "<<result<<"\n"; }
    if(!rgb) {
    if (!result) { result=cache_eviction_commands(); if(result) std::cerr<<"cache_eviction_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_target_commands(); if(result) std::cerr<<"scene_target_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_sprite_commands(); if(result) std::cerr<<"scene_sprite_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_fractional_effect_commands(); if(result) std::cerr<<"scene_fractional_effect_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_relative_motion(); if(result) std::cerr<<"scene_relative_motion failed: "<<result<<"\n"; }
    if (!result) { result=scene_parallax_layers(); if(result) std::cerr<<"scene_parallax_layers failed: "<<result<<"\n"; }
    if (!result) { result=scene_parallax_boundary_coverage(); if(result) std::cerr<<"scene_parallax_boundary_coverage failed: "<<result<<"\n"; }
    if (!result) { result=scene_weather_commands(); if(result) std::cerr<<"scene_weather_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_terrain_seams(); if(result) std::cerr<<"scene_terrain_seams failed: "<<result<<"\n"; }
    if (!result) { result=scene_rectangle_commands(); if(result) std::cerr<<"scene_rectangle_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_glyph_commands(); if(result) std::cerr<<"scene_glyph_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_sampled_commands(); if(result) std::cerr<<"scene_sampled_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_copy_commands(); if(result) std::cerr<<"scene_copy_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_shadow_commands(); if(result) std::cerr<<"scene_shadow_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_logical_commands(); if(result) std::cerr<<"scene_logical_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_logical_source_commands(); if(result) std::cerr<<"scene_logical_source_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_external_copy_commands(); if(result) std::cerr<<"scene_external_copy_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_resize_commands(); if(result) std::cerr<<"scene_resize_commands failed: "<<result<<"\n"; }
    if (!result) { result=scene_scoped_commands(); if(result) std::cerr<<"scene_scoped_commands failed: "<<result<<"\n"; }
    if (!result) { result=logical_sprite_origin_projection(); if(result) std::cerr<<"logical_sprite_origin_projection failed: "<<result<<"\n"; }
    if (!result) { result=logical_shadow_projection(); if(result) std::cerr<<"logical_shadow_projection failed: "<<result<<"\n"; }
    if (!result) { result=mixed_commands(); if(result) std::cerr<<"mixed_commands failed: "<<result<<"\n"; }
    if (!result) { result=shadow_commands(); if(result) std::cerr<<"shadow_commands failed: "<<result<<"\n"; }
    if (!result) { result=ownership_commands(); if(result) std::cerr<<"ownership_commands failed: "<<result<<"\n"; }
    if (!result) { result=external_copy_commands(); if(result) std::cerr<<"external_copy_commands failed: "<<result<<"\n"; }
    if (!result) { result=glyph_commands(); if(result) std::cerr<<"glyph_commands failed: "<<result<<"\n"; }
    if (!result) { result=sampled_effect_commands(); if(result) std::cerr<<"sampled_effect_commands failed: "<<result<<"\n"; }
    if (!result) { result=capture_commands(); if(result) std::cerr<<"capture_commands failed: "<<result<<"\n"; }
    if (!result) { result=persistent_lut_commands(); if(result) std::cerr<<"persistent_lut_commands failed: "<<result<<"\n"; }
    if (!result) { result=tiled_sprite_parity(); if(result) std::cerr<<"tiled_sprite_parity failed: "<<result<<"\n"; }
    if (!result) { result=tiled_atlas_lru(); if(result) std::cerr<<"tiled_atlas_lru failed: "<<result<<"\n"; }
    if (!result) { result=tiled_sampled_parity(); if(result) std::cerr<<"tiled_sampled_parity failed: "<<result<<"\n"; }
    if (!result) { result=universal_tile_frame(); if(result) std::cerr<<"universal_tile_frame failed: "<<result<<"\n"; }
    if (!result) { result=context_recreation(window); if(result) std::cerr<<"context_recreation failed: "<<result<<"\n"; }
    }
    if (result) std::cerr<<vd_gl_scene_error()<<"\n";
    vd_gl_quit();
  } else std::cerr<<(reason?reason:SDL_GetError())<<"\n";
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  if (result) std::cerr<<"GPU integration failed: "<<result<<"\n";
  return result;
}
