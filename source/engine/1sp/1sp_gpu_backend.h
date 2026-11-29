#pragma once
#include "1sp_render.h"
#include "1sp_gl.h"

namespace ff_render {
// Single indexed scene, one owning render thread/context. The caller must end
// the pass before resizing/destroying the GL context or using legacy GL paths.
// A new pass clears the scene; capture is explicit, never per command.
class GpuBackend final : public Backend {
  SurfaceView root_;
  bool active_=false;
  void fail() {
    end();
    if(root_.storage) root_.storage->invalidateGpu();
    throw std::logic_error("strict GPU command failed");
  }
public:
  GpuBackend()=default;
  GpuBackend(const GpuBackend&)=delete;
  GpuBackend& operator=(const GpuBackend&)=delete;
  ~GpuBackend() override { end(); }
  void begin(SurfaceView root, uint8_t color) {
    if(active_) throw std::logic_error("GPU pass already active");
    root.validate();
    const auto bounds=root.storage->bounds();
    if(root.storage->role()!=Role::visual || root.rect.x || root.rect.y ||
       root.rect.w!=bounds.w || root.rect.h!=bounds.h)
      throw std::logic_error("GPU pass requires visual root");
    root_=root;
    if(!vd_gl_scene_resize(bounds.w,bounds.h) || !vd_gl_scene_begin(color)) fail();
    active_=true;
    root_.storage->gpuWritten();
  }
  void end() {
    if(active_) { vd_gl_scene_end(); active_=false; }
  }
  // Capture while the pass owns the scene; the returned bytes are tightly
  // packed and independent of the surface stride.
  std::vector<uint8_t> capture() {
    if(!active_) throw std::logic_error("no GPU pass");
    root_.validate();
    std::vector<uint8_t> bytes(size_t(root_.rect.w)*root_.rect.h);
    if(!vd_gl_scene_read_indices(bytes.data(),bytes.size())) fail();
    return bytes;
  }
  void execute(const Command& c) override {
    if(!active_) throw std::logic_error("no GPU pass");
    try {
      root_.validate(); c.destination.validate(); c.source.validate();
      const auto& d=c.destination;
      if(!d.aliases(root_) || c.coordinates!=Coordinates::parity)
        throw std::logic_error("unsupported GPU destination or coordinates");
      const Rect a=c.op==Operation::clear?Rect{0,0,d.rect.w,d.rect.h}:c.area;
      if(!contains({0,0,d.rect.w,d.rect.h},a) || !contains(c.clip,a))
        throw std::logic_error("unresolved GPU command");
      if(c.op!=Operation::clear && c.op!=Operation::rectangle &&
         c.op!=Operation::effect && c.op!=Operation::copy)
        throw std::logic_error("GPU operation not migrated");
      if(!a.w || !a.h) return;
      const int x=d.rect.x+a.x,y=d.rect.y+a.y;
      int ok=0;
      if(c.op==Operation::clear || c.op==Operation::rectangle) {
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,c.color,nullptr);
      } else if(c.op==Operation::effect) {
        if(c.lut.size()!=256) throw std::logic_error("GPU rectangle LUT size");
        ok=vd_gl_scene_rectangle(x,y,a.w,a.h,0,c.lut.data());
      } else {
        const auto& s=c.source;
        const auto b=c.sourceArea;
        if(!s.aliases(root_) || b.w!=a.w || b.h!=a.h ||
           !contains({0,0,s.rect.w,s.rect.h},b) ||
           c.transparent < -1 || c.transparent > 255)
          throw std::logic_error("unsupported GPU copy source");
        const int sx=s.rect.x+b.x,sy=s.rect.y+b.y;
        const bool overlap=x<sx+a.w && sx<x+a.w && y<sy+a.h && sy<y+a.h;
        // The current GL copy helper implements legacy row traversal, not
        // snapshot semantics for overlapping rectangles.
        if(c.copyOrder==CopyOrder::snapshot && overlap && (x!=sx || y!=sy))
          throw std::logic_error("GPU overlapping snapshot copy not migrated");
        ok=vd_gl_scene_copy(sx,sy,x,y,a.w,a.h,c.transparent);
      }
      if(!ok) throw std::logic_error("GL operation failed");
    } catch(...) {
      end();
      root_.storage->invalidateGpu();
      throw;
    }
  }
};
} // namespace ff_render
