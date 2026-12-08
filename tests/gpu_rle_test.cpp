#include "1sp_gpu_rle.h"
#include "1sp_gpu_sparse.h"
#include <iostream>
#include <vector>
using namespace ff_gpu;
// Independent pixel-center oracle for half-open raster bounds. A covered
// source texel must occur exactly once; no pixel may occur twice, even if
// adjacent bands touch or a blend effect is applied multiple times.
static bool sparse_regression() {
  constexpr int w=128,h=96;
  std::vector<uint8_t> pixels(w*h*2);
  for(int pattern=0;pattern<7;++pattern) {
    std::fill(pixels.begin(),pixels.end(),0);
    uint32_t covered=0;
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
      bool on=pattern==0?false:pattern==1?true:
        pattern==2?(x>=61&&x<65&&y>=42&&y<45):
        pattern==3?((x>=5&&x<13&&y>=7&&y<15)||(x>=113&&x<121&&y>=77&&y<85)):
        pattern==4?(x>=y&&x<y+3):
        pattern==5?(x==0||x==w-1||y==0||y==h-1):
        ((x*13+y*37)%109==0);
      if(on) { pixels[2*(y*w+x)+1]=1; ++covered; }
    }
    const auto plan=sparse_plan(pixels.data(),w,h);
    if(plan.covered!=covered || plan.count>sparse_max_parts ||
       (pattern==0 && (!plan.useful||plan.count!=0)) ||
       (pattern==1 && plan.useful) ||
       (pattern==2 && (plan.count!=1||plan.tight!=SparseRect{61,42,65,45})) ||
       (pattern==3 && plan.count<2)) return false;
    for(int step:{32768,65536,98304,131072}) for(int sign:{-1,1})
      for(int offset:{-7*65536,-32768,0,32768,65535}) {
        int q[]={offset,offset,step*w,sign*step*h};
        if(sign<0) q[1]+=step*h;
        const int clip[]={3,4,125,93};
        if(!sparse_exact(q,w,h)) return false;
        std::array<SparseRect,sparse_max_parts> regions{};
        unsigned n=sparse_regions(plan,q,clip,w,h,regions);
        for(int y=clip[1];y<clip[3];++y) for(int x=clip[0];x<clip[2];++x) {
          unsigned hits=0;
          for(unsigned i=0;i<n;++i) {
            const auto& r=regions[i];
            hits+=x>=r[0]&&x<r[2]&&y>=r[1]&&y<r[3];
          }
          if(hits>1) return false;
          const int dx=x*65536+32768-offset,dy=y*65536+32768-offset;
          bool on=false;
          if(dx>=0&&dx<step*w&&dy>=0&&dy<step*h) {
            const int tx=dx/step,ty=sign<0?h-1-dy/step:dy/step;
            on=pixels[2*(ty*w+tx)+1]!=0;
          }
          if(on&&!hits) return false;
        }
      }
  }
  int fractional[]={0,0,w*65536+1,h*65536};
  return !sparse_exact(fractional,w,h);
}

int main()
{
  if(!sparse_regression()) { std::cerr<<"sparse coverage regression\n"; return 1; }
  // Row 0: skip 1, literal [0,7], skip 1, fill [9,9].
  // Row 1: entirely transparent.
  const std::vector<std::uint8_t> rle = {
    13,0, 2,0, 1,0, 2,0, 0,7, 1,0, 254,255, 9,
    0,0, 255,255
  };
  IndexedSprite sprite;
  const std::vector<std::uint8_t> expected = {
    0,0, 0,1, 7,1, 0,0, 9,1, 9,1,
    0,0, 0,0, 0,0, 0,0, 0,0, 0,0
  };
  auto check = [](bool ok, const char* msg) {
    if (!ok) std::cerr << msg << '\n';
    return ok;
  };
  if (!check(decode_sprite(rle.data(), rle.size(), 6, 2, 12, sprite), "valid RLE") ||
      !check(sprite.width == 6 && sprite.height == 2 && sprite.pixels == expected, "index/coverage mismatch"))
    return 1;
  for (std::size_t n = 0; n < rle.size(); ++n)
    if (!check(!decode_sprite(rle.data(), n, 6, 2, 12, sprite), "truncated definition accepted"))
      return 1;
  if (!check(!decode_sprite(rle.data(), rle.size(), 5, 2, 12, sprite), "row overflow accepted") ||
      !check(!decode_sprite(rle.data(), rle.size(), 6, 2, 11, sprite), "budget ignored") ||
      !check(!decode_sprite(rle.data(), rle.size(), 6, 1, 12, sprite), "wrong height accepted") ||
      !check(sprite.width == 6 && sprite.height == 2 && sprite.pixels == expected, "failure changed output"))
    return 1;
  auto malformed = rle;
  malformed[6] = 0; // zero count: not produced by legacy encoder
  if (!check(!decode_sprite(malformed.data(), malformed.size(), 6, 2, 12, sprite), "zero run accepted"))
    return 1;
  // A zero-valued fill is covered, and bytes after the terminator are not ours.
  const std::uint8_t fill_zero[]={7,0,1,0,0,0,253,255,0,255,255,42};
  IndexedSprite zero;
  if (!check(decode_sprite(fill_zero,sizeof(fill_zero),3,1,3,zero), "zero fill/trailing bytes") ||
      !check(zero.pixels == std::vector<std::uint8_t>{0,1,0,1,0,1}, "zero fill coverage")) return 1;
  // Mutate fields independently; malformed input must preserve the prior result.
  for (auto field : {0,2,4,6,10,12,15,17}) {
    auto bad=rle;
    bad[field]=(field==12 || field==17) ? 0 : 255;
    if (!check(!decode_sprite(bad.data(),bad.size(),6,2,12,sprite), "malformed word accepted") ||
        !check(sprite.pixels==expected, "malformed word changed output")) return 1;
  }
  if (!check(!decode_sprite(nullptr,rle.size(),6,2,12,sprite), "null input accepted") ||
      !check(!decode_sprite(rle.data(),rle.size(),0,2,12,sprite), "zero width accepted") ||
      !check(!decode_sprite(rle.data(),rle.size(),6,0,12,sprite), "zero height accepted")) return 1;
  // Adjacent literal and fill runs have identical coverage but different
  // legacy scaled write ordering. Preserve the encoded boundary.
  const std::uint8_t adjacent[]={13,0,2,0,0,0,2,0,1,2,0,0,254,255,3,255,255};
  std::vector<SpriteRun> runs;
  if(!check(decode_sprite(adjacent,sizeof(adjacent),4,1,4,sprite,&runs),
            "ordered run decode") ||
     !check(runs.size()==2 && runs[0].row==0 && runs[0].x==0 &&
            runs[0].count==2 && !runs[0].fill && runs[1].row==0 &&
            runs[1].x==2 && runs[1].count==2 && runs[1].fill,
            "ordered run boundaries")) return 1;
  if(!check(!decode_sprite(adjacent,sizeof(adjacent)-1,4,1,4,sprite,&runs),
            "truncated ordered run accepted") ||
     !check(runs.size()==2 && runs[1].x==2 && runs[1].fill,
            "failed decode changed run output")) return 1;
  return 0;
}
