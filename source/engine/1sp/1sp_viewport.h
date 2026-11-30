#pragma once
// CPU/GPU presentation geometry, independent of SDL and simulation.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace ff_render {
struct Viewport {
  int x=0,y=0,w=0,h=0;
  int sharp=0;
  bool valid() const { return w>0 && h>0; }
};
// Drawable pixels, top-left origin, half-open rectangle; window points are
// a separate input coordinate space. Subtraction avoids signed overflow.
inline bool viewport_fits(Viewport rect,int drawable_w,int drawable_h) {
  return drawable_w>0 && drawable_h>0 && rect.valid() &&
    rect.x>=0 && rect.y>=0 && rect.w<=drawable_w && rect.h<=drawable_h &&
    rect.x<=drawable_w-rect.w && rect.y<=drawable_h-rect.h;
}
// Legacy picture = hires art grid (2 texels/world unit) times Screen::k.
// Fit uses whole multiples where possible unless fill is enabled; stretch
// changes only display aspect (6:5 vertical), never the world extent.
// Odd leftover pixels belong to the right/bottom letterbox.
inline Viewport picture_viewport(int width,int height,int out_w,int out_h,
                                 bool stretch,bool fill) {
  if(width<=0 || height<=0 || out_w<=0 || out_h<=0) return {};
  const double aspect_h=stretch?height*1.2:height;
  double scale=std::min(out_w/double(width),out_h/aspect_h);
  if(scale>=1 && !fill) scale=std::floor(scale);
  const int w=std::min(out_w,int(width*scale));
  const int h=std::min(out_h,int(aspect_h*scale));
  if(w<=0 || h<=0) return {};
  const int k=int(std::ceil(std::max(scale,aspect_h*scale/height)));
  return {(out_w-w)/2,(out_h-h)/2,w,h,
          fill&&k>=2&&(int64_t(w)!=int64_t(width)*k||int64_t(h)!=int64_t(height)*k)?k:0};
}
// Map each shared edge independently, so adjacent rectangles remain adjacent.
// Inputs are fixed-point legacy picture pixels; outputs are fixed-point native pixels.
// Caller supplies positive dimensions and bounded picture geometry.
inline int64_t project_edge(int64_t edge16,int picture_extent,int native_extent) {
  if(picture_extent<=0 || native_extent<=0) return 0;
  // Quotient/remainder avoid overflow for the signed 32-bit picture pixel range.
  const int64_t q=edge16/picture_extent,r=edge16%picture_extent;
  return q*native_extent+(r*native_extent)/picture_extent;
}
// Presentation-only centered extent. Keep stock simulation dimensions independent.
// Fixed-point margins preserve the center even for odd expanded dimensions.
struct ZoomExtent {
  int width=0,height=0,base_w=0,base_h=0,percent=100;
  bool valid() const { return width>0 && height>0; }
  int64_t extraX16() const { return int64_t(width-base_w)*32768; }
  int64_t extraY16() const { return int64_t(height-base_h)*32768; }
  int gatherExtraX() const { return (width-base_w+1)/2; }
  int gatherExtraY() const { return (height-base_h+1)/2; }
};
inline ZoomExtent zoom_extent(int width,int height,int percent) {
  if(width<=0||height<=0||width>32767||height>32767) return {};
  percent=std::max(100,std::min(150,percent));
  const int w=int((int64_t(width)*percent+50)/100);
  const int h=int((int64_t(height)*percent+50)/100);
  if(w>32767||h>32767) return {};
  return {w,h,width,height,percent};
}
// Logical picture dimensions and centered margins for the expanded world
// token. These are art-grid pixels, not physical drawable pixels.
struct ZoomPicture {
  int width=0,height=0,margin_x=0,margin_y=0;
  bool valid() const { return width>0 && height>0; }
};
inline ZoomPicture zoom_picture(const ZoomExtent& z,int stock_w,int stock_h) {
  if(!z.valid()||z.base_w<=0||z.base_h<=0||stock_w<=0||stock_h<=0||
     stock_w%z.base_w||stock_h%z.base_h||
     stock_w/z.base_w!=stock_h/z.base_h) return {};
  const int scale=stock_w/z.base_w;
  const int64_t w=int64_t(z.width)*scale,h=int64_t(z.height)*scale;
  if(w<stock_w||h<stock_h||w>32767||h>32767) return {};
  return {int(w),int(h),int(w-stock_w)/2,int(h-stock_h)/2};
}
// World coordinates relative to the unzoomed camera origin. HUD callers
// continue to use project_edge with the unzoomed extent instead.
inline int64_t project_zoom_edge(int64_t edge16,int base_extent,int expanded_extent,int native_extent) {
  if(base_extent<=0||expanded_extent<base_extent||native_extent<=0) return 0;
  return project_edge(edge16+int64_t(expanded_extent-base_extent)*32768,
                      expanded_extent,native_extent);
}
// Inverse mapping into the same unzoomed camera-relative coordinate system.
inline int64_t unproject_zoom_edge(int64_t edge16,int base_extent,int expanded_extent,int native_extent) {
  if(base_extent<=0||expanded_extent<base_extent||native_extent<=0) return 0;
  return project_edge(edge16,native_extent,expanded_extent)-
         int64_t(expanded_extent-base_extent)*32768;
}
// Only an active native mission aiming frame uses the zoomed input rectangle.
inline int input_zoom_percent(bool native,bool aiming,int percent) {
  return native&&aiming?std::max(100,std::min(150,percent)):100;
}
// The existing input protocol represents only the stock rectangle. Project
// that rectangle into the displayed world, then convert to window coordinates.
// Expanded margins therefore clamp to stock input endpoints, not new wire values.
inline Viewport stock_input_viewport(Viewport dst,int base_w,int base_h,
                                     int stock_w,int stock_h,int percent,
                                     int out_w,int out_h,int win_w,int win_h) {
  if(!viewport_fits(dst,out_w,out_h)||win_w<=0||win_h<=0||
     stock_w<=0||stock_h<=0||stock_w>base_w||stock_h>base_h) return {};
  const auto z=zoom_extent(base_w,base_h,percent);
  if(!z.valid()) return {};
  auto edge=[](int offset,int length,int expanded,int stock,bool end,int output,int window) {
    // Retain the fractional drawable edge until window conversion. Split
    // the rational into quotient/remainder to avoid a triple product.
    const int64_t den=2LL*expanded;
    const int64_t num=int64_t(length)*(expanded+(end?stock:-stock));
    const int64_t pos=int64_t(offset)+num/den;
    const int64_t scaled=pos*window;
    // With a viewport inside the drawable all terms are nonnegative.
    return int(scaled/output+
      ((scaled%output)*den+(num%den)*window)/(int64_t(output)*den));
  };
  const int l=edge(dst.x,dst.w,z.width,stock_w,false,out_w,win_w);
  const int r=edge(dst.x,dst.w,z.width,stock_w,true,out_w,win_w);
  const int u=edge(dst.y,dst.h,z.height,stock_h,false,out_h,win_h);
  const int d=edge(dst.y,dst.h,z.height,stock_h,true,out_h,win_h);
  return {l,u,r-l,d-u,0};
}
// Half-size stock HUD: horizontally centered, top and bottom panels retain
// their respective vertical anchors. All extents are legacy picture pixels.
struct HalfHudLayout {
  int left=0,width=0,height=0,stock_w=0,stock_h=0;
  bool valid() const { return width>0 && height>0; }
  int destX(int x) const { return left+x/2; }
  int destY(int y) const {
    return y<stock_h/2?y/2:height-(stock_h-y+1)/2;
  }
};
inline HalfHudLayout half_hud_layout(int width,int height,int stock_w,int stock_h) {
  if(stock_w<=0||stock_h<=0||width<stock_w||height!=stock_h||
     stock_w%2||stock_h%4) return {};
  return {(width-stock_w/2)/2,width,height,stock_w,stock_h};
}
// Seed a full-resolution scratch from the exact destination indices before
// drawing the HUD. Downsampling afterward preserves untouched world indices
// and palette LUT effects, unlike a transparent-key overlay.
template<class Draw> inline bool half_hud_compose(uint8_t* dst,int stride,
    int width,int height,int stock_w,int stock_h,uint8_t* scratch,Draw draw) {
  const auto l=half_hud_layout(width,height,stock_w,stock_h);
  if(!l.valid()||!dst||!scratch||stride<width) return false;
  for(int y=0;y<stock_h;++y)
    for(int x=0;x<stock_w;++x)
      scratch[size_t(y)*stock_w+x]=dst[size_t(l.destY(y))*stride+l.destX(x)];
  draw();
  // Pick one consistent sample per 2x2 original-art block.
  for(int y=1;y<stock_h;y+=2)
    for(int x=1;x<stock_w;x+=2)
      dst[size_t(l.destY(y))*stride+l.destX(x)]=scratch[size_t(y)*stock_w+x];
  return true;
}
// Native HUD coordinates retain the original full-picture origin. Halve
// horizontal displacement about the center and vertical displacement about
// the relevant screen edge, before projecting to drawable pixels.
inline int64_t half_hud_x(int64_t x,int width) {
  return x/2+int64_t(width)*16384;
}
inline int64_t half_hud_y(int64_t y,int height,bool bottom) {
  return y/2+(bottom?int64_t(height)*32768:0);
}
// Half-open coverage [left,right) at pixel centers i+0.5. Both endpoints
// use ceil(edge-0.5); adjacent quads share the same boundary, including
// negative positions and exact half ties. Clamp before integer conversion.
// Floating callers must reject non-finite geometry before invoking this.
inline int pixel_center_edge(double edge,int limit) {
  if(limit<=0 || edge<=0.5) return 0;
  if(edge>=double(limit)+0.5) return limit;
  return int(std::ceil(edge-0.5));
}
// Exact signed 16.16 variant of the same coverage rule.
// Division/remainder avoids subtracting from INT64_MIN.
inline int fixed_pixel_edge(int64_t edge,int limit) {
  if(limit<=0 || edge<=32768) return 0;
  const int64_t n=edge-32768;
  const int64_t pixel=n/65536+(n%65536!=0);
  return int(std::min<int64_t>(pixel,limit));
}
// A translated destination pixel center samples floor(center + displacement).
// Exact half ties select the increasing coordinate, including negative shifts.
// Inputs are bounded integer picture displacements and positive dimensions.
inline int project_translation(int displacement,int picture_extent,int native_extent) {
  if(picture_extent<=0 || native_extent<=0) return 0;
  const int64_t n=int64_t(displacement)*native_extent;
  int64_t q=n/picture_extent,r=n%picture_extent;
  if(r<0) { --q; r+=picture_extent; }
  return int(q+(2*r>=picture_extent));
}
struct NativeQuad { int64_t x,y,w,h; };
inline NativeQuad project_quad(int64_t x,int64_t y,int64_t w,int64_t h,
                               int pw,int ph,int nw,int nh) {
  const auto l=project_edge(x,pw,nw),top=project_edge(y,ph,nh);
  return {l,top,project_edge(x+w,pw,nw)-l,project_edge(y+h,ph,nh)-top};
}
}
