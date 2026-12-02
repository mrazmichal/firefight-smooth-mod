// R4: ordered shcopy spans in root picture coordinates, independent of GL.
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <limits>
#include <algorithm>
#include <cmath>

namespace ff_gpu {
struct CopySpan { int x,y,count; };

// Validate the complete definition and every source address before publishing
// the ordered writes. The root is tightly packed; view clipping is resolved
// by the caller. Literal and fill traversal deliberately differ at scale>1.
inline bool shcopy_spans(const std::uint8_t* data, std::size_t size,
                        int width,int height,int x,int y,int k,bool mirror,
                        int root_w,int root_h,int clip_x,int clip_y,int clip_w,int clip_h,
                        std::int64_t offset,std::vector<CopySpan>& out)
{
  if (!data || width<=0 || height<=0 || k<=0 || root_w<=0 || root_h<=0 ||
      clip_x<0 || clip_y<0 || clip_w<0 || clip_h<0 ||
      clip_x>root_w || clip_y>root_h || clip_w>root_w-clip_x || clip_h>root_h-clip_y ||
      std::size_t(height)>size/2) return false;
  using I=std::int64_t;
  const I total=I(root_w)*root_h;
  if (offset<=-total || offset>=total) return false;
  std::vector<CopySpan> spans;
  std::size_t p=0;
  auto word=[&](std::size_t end,unsigned& v) {
    if (p>end || end-p<2) return false;
    v=unsigned(data[p])|(unsigned(data[p+1])<<8); p+=2; return true;
  };
  auto emit=[&](I xa,I xb,I ya,I yb) {
    xa=std::max(xa,I(clip_x)); xb=std::min(xb,I(clip_x)+clip_w);
    ya=std::max(ya,I(clip_y)); yb=std::min(yb,I(clip_y)+clip_h);
    if (xa>=xb || ya>=yb) return true;
    for (I yy=ya;yy<yb;++yy) {
      I first=yy*root_w+xa+offset, last=yy*root_w+xb-1+offset;
      if (first<0 || last>=total) return false;
      spans.push_back({int(xa),int(yy),int(xb-xa)});
    }
    return true;
  };
  for (int row=0;row<height;++row) {
    unsigned len;
    if (!word(size,len) || len>=0x8000 || len>size-p) return false;
    if (!len) continue;
    auto end=p+len;
    unsigned runs;
    if (!word(end,runs) || !runs || runs>=0x8000) return false;
    I pos=0, ya=I(y)+I(mirror?height-1-row:row)*k;
    for (unsigned run=0;run<runs;++run) {
      unsigned skip,raw;
      if (!word(end,skip) || !word(end,raw) || skip>=0x8000 || !raw) return false;
      pos+=skip;
      bool fill=raw>=0x8000;
      unsigned n=fill?65536u-raw:raw;
      if (pos+n>width || (fill?1u:n)>end-p) return false;
      if (fill || k==1) {
        if (!emit(I(x)+pos*k,I(x)+(pos+n)*k,ya,ya+k)) return false;
      } else {
        for (unsigned i=0;i<n;++i)
          if (!emit(I(x)+(pos+i)*k,I(x)+(pos+i+1)*k,ya,ya+k)) return false;
      }
      pos+=n; p+=fill?1u:n;
    }
    if (p!=end) return false;
  }
  unsigned marker;
  if (!word(size,marker) || marker!=0xffff) return false;
  out.swap(spans);
  return true;
}
// Native shadow traversal: preserve the legacy distinction between a fill
// run (row-major rectangle) and literal texels (each texel rectangle first).
// Translation is an explicit physical x/y offset, not a legacy byte address.
// Validate all source pixels before exposing any ordered writes.
inline bool native_shcopy_spans(const std::uint8_t* data,std::size_t size,
    int width,int height,double x,double y,double w,double h,bool mirror,
    int root_w,int root_h,int clip_x,int clip_y,int clip_w,int clip_h,
    int source_dx,int source_dy,std::vector<CopySpan>& out)
{
  if(!data||width<=0||height<=0||std::size_t(height)>size/2||
     root_w<=0||root_h<=0||clip_x<0||clip_y<0||clip_w<0||clip_h<0||
     clip_x>root_w||clip_y>root_h||clip_w>root_w-clip_x||clip_h>root_h-clip_y||
     !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||
     !std::isfinite(x+w)||!std::isfinite(y+h)||w<=0||h<=0) return false;
  std::vector<CopySpan> spans;
  std::size_t p=0;
  auto word=[&](std::size_t end,unsigned& v) {
    if(p>end||end-p<2) return false;
    v=unsigned(data[p])|(unsigned(data[p+1])<<8); p+=2; return true;
  };
  auto edge=[](double v,int limit) {
    return int(std::max(0.0,std::min(double(limit),std::ceil(v-0.5))));
  };
  auto emit=[&](int start,int finish,int row) {
    int l=std::max(clip_x,edge(x+(w*double(start))/width,root_w));
    int r=std::min(clip_x+clip_w,edge(x+(w*double(finish))/width,root_w));
    int t=std::max(clip_y,edge(y+(h*double(row))/height,root_h));
    int b=std::min(clip_y+clip_h,edge(y+(h*double(row+1))/height,root_h));
    if(l>=r||t>=b) return true;
    using I=std::int64_t;
    if(I(l)+source_dx<0||I(r)+source_dx>root_w||
       I(t)+source_dy<0||I(b)+source_dy>root_h) return false;
    for(int yy=t;yy<b;++yy) spans.push_back({l,yy,r-l});
    return true;
  };
  for(int row=0;row<height;++row) {
    unsigned len;
    if(!word(size,len)||len>=0x8000||len>size-p) return false;
    if(!len) continue;
    const auto end=p+len;
    unsigned runs;
    if(!word(end,runs)||!runs||runs>=0x8000) return false;
    int pos=0;
    const int dest_row=mirror?height-1-row:row;
    for(unsigned run=0;run<runs;++run) {
      unsigned skip,raw;
      if(!word(end,skip)||!word(end,raw)||skip>=0x8000||
         skip>unsigned(width-pos)||!raw) return false;
      pos+=int(skip);
      const bool fill=raw>=0x8000;
      const unsigned n=fill?65536u-raw:raw;
      if(n>unsigned(width-pos)||(fill?1u:n)>end-p) return false;
      if(fill) {
        if(!emit(pos,pos+int(n),dest_row)) return false;
      } else {
        for(unsigned i=0;i<n;++i)
          if(!emit(pos+int(i),pos+int(i)+1,dest_row)) return false;
      }
      pos+=int(n); p+=fill?1u:n;
    }
    if(p!=end) return false;
  }
  unsigned marker;
  if(!word(size,marker)||marker!=0xffff) return false;
  out.swap(spans);
  return true;
}
} // namespace ff_gpu
