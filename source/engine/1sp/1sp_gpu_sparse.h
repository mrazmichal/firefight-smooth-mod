#pragma once
// Immutable geometry derived from decoded RLE coverage. Does not change
// artwork, texture coordinates, palette indices, or simulation data.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace ff_gpu {
constexpr unsigned sparse_max_parts=8;
using SparseRect=std::array<int,4>; // half-open x0,y0,x1,y1
inline uint64_t sparse_area(const SparseRect& r) {
  return uint64_t(std::max(0,r[2]-r[0]))*std::max(0,r[3]-r[1]);
}
struct SparsePlan {
  SparseRect tight{};
  std::array<SparseRect,sparse_max_parts> parts{};
  uint32_t covered=0;
  unsigned count=0;
  bool useful=false;
};
inline SparsePlan sparse_plan(const uint8_t* pixels,int w,int h) {
  SparsePlan plan;
  if(!pixels || w<=0 || h<=0 || w>2048 || h>2048) return plan;
  struct Span { int lo=2048,hi=0; };
  std::vector<Span> rows(h),cols(w);
  SparseRect tight{w,h,0,0};
  for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
    if(!pixels[2*(std::size_t(y)*w+x)+1]) continue;
    ++plan.covered;
    rows[y].lo=std::min(rows[y].lo,x); rows[y].hi=std::max(rows[y].hi,x+1);
    cols[x].lo=std::min(cols[x].lo,y); cols[x].hi=std::max(cols[x].hi,y+1);
    tight[0]=std::min(tight[0],x); tight[1]=std::min(tight[1],y);
    tight[2]=std::max(tight[2],x+1); tight[3]=std::max(tight[3],y+1);
  }
  if(!plan.covered) { plan.useful=true; return plan; }
  plan.tight=tight; plan.parts[0]=tight; plan.count=1;
  const uint64_t full=uint64_t(w)*h, area=sparse_area(tight);
  // Dense and small artwork needs no subdivision. Try bounded disjoint
  // horizontal/vertical bands for large sparse shapes. Each band's rectangle
  // encloses every covered texel in that band, including covered index zero.
  uint64_t best=area;
  if(area>=4096 && uint64_t(plan.covered)*4<area*3) {
    for(int axis=0;axis<2;++axis) for(int bands:{2,4,8}) {
      const auto& spans=axis?rows:cols;
      const int lo=tight[axis], hi=tight[axis+2];
      if(hi-lo<bands) continue;
      std::array<SparseRect,sparse_max_parts> candidate{};
      unsigned n=0; uint64_t sum=0;
      for(int b=0;b<bands;++b) {
        const int first=lo+(hi-lo)*b/bands,last=lo+(hi-lo)*(b+1)/bands;
        int a=hi,z=0,c=2048,d=0;
        for(int i=first;i<last;++i) if(spans[i].lo<spans[i].hi) {
          a=std::min(a,i); z=std::max(z,i+1);
          c=std::min(c,spans[i].lo); d=std::max(d,spans[i].hi);
        }
        if(a>=z) continue;
        const SparseRect rect=axis?SparseRect{c,a,d,z}:SparseRect{a,c,z,d};
        candidate[n++]=rect; sum+=sparse_area(rect);
      }
      if(!n) continue;
      const uint64_t score=sum+uint64_t(n-1)*256;
      if(score<best && sum*100<=area*85) {
        best=score; plan.parts=candidate; plan.count=n;
      }
    }
  }
  plan.useful=area<full || plan.count>1;
  return plan;
}
// Project only the raster bounds, never the original sampling quad. The
// shader's exact path uses d/(extent/texels). Non-integral fixed-point texel
// steps use interpolated UVs and are intentionally left unchanged.
inline bool sparse_exact(const int* q,int w,int h) {
  return w>0 && h>0 && q[2]>0 && q[3]!=0 && q[2]%w==0 && q[3]%h==0;
}
inline int sparse_edge(int64_t f) {
  const int64_t n=f-32768;
  return int(n>=0?(n+65535)/65536:n/65536);
}
inline SparseRect sparse_project(const int* q,const int* clip,int w,int h,const SparseRect& r) {
  const int64_t sx=q[2]/w,sy=(q[3]<0?-int64_t(q[3]):int64_t(q[3]))/h;
  const int64_t ox=q[0],oy=std::min(int64_t(q[1]),int64_t(q[1])+q[3]);
  const int a=q[3]<0?h-r[3]:r[1],b=q[3]<0?h-r[1]:r[3];
  return {std::max(clip[0],sparse_edge(ox+sx*r[0])),
          std::max(clip[1],sparse_edge(oy+sy*a)),
          std::min(clip[2],sparse_edge(ox+sx*r[2])),
          std::min(clip[3],sparse_edge(oy+sy*b))};
}
// Select tight bounds or split bands using actual clipped destination area.
// Returning zero parts means no covered texel can reach the destination.
inline unsigned sparse_regions(const SparsePlan& plan,const int* q,const int* clip,int w,int h,
                                std::array<SparseRect,sparse_max_parts>& out) {
  if(!plan.covered) return 0;
  const auto tight=sparse_project(q,clip,w,h,plan.tight);
  const uint64_t area=sparse_area(tight);
  if(!area) return 0;
  out[0]=tight;
  if(plan.count<=1) return 1;
  std::array<SparseRect,sparse_max_parts> candidate{};
  uint64_t sum=0; unsigned n=0;
  for(unsigned i=0;i<plan.count;++i) {
    auto part=sparse_project(q,clip,w,h,plan.parts[i]);
    const uint64_t a=sparse_area(part);
    if(a) { candidate[n++]=part; sum+=a; }
  }
  if(!n) return 0;
  if(sum+uint64_t(n-1)*256<area && (n==1 || sum*100<=area*85)) {
    out=candidate; return n;
  }
  return 1;
}
} // namespace ff_gpu
