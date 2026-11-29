#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <limits>

namespace ff_gpu {
// GL-independent shelf allocator. A page is recycled only when all queued
// users have released their pins. The backend owns and uploads page textures.
class AtlasAllocator {
public:
  struct Handle {
    std::size_t page = 0;
    std::uint64_t generation = 0;
    int x = 0, y = 0, w = 0, h = 0;
  };
  AtlasAllocator(int requested, int texture_limit, std::size_t budget)
    : side_(requested > 0 && texture_limit > 0 ?
        (requested < texture_limit ? requested : texture_limit) : 0) {
    if (side_ && std::size_t(side_) <= budget / 2 / std::size_t(side_)) {
      page_bytes_ = std::size_t(side_) * std::size_t(side_) * 2;
      max_pages_ = budget / page_bytes_;
    }
  }
  AtlasAllocator(const AtlasAllocator&) = delete;
  AtlasAllocator& operator=(const AtlasAllocator&) = delete;
  int side() const { return side_; }
  std::size_t bytes() const { return pages_.size() * page_bytes_; }
  std::size_t pages() const { return pages_.size(); }
  // Returns false for oversize or exhausted pinned pages. Caller may flush
  // and retry, or use a separately budgeted standalone texture.
  bool allocate(int w, int h, Handle& out) {
    out = {};
    if (w <= 0 || h <= 0 || w > side_ || h > side_ || !max_pages_) return false;
    for (std::size_t i=0; i<pages_.size(); ++i)
      if (place(i,w,h,out)) return true;
    if (pages_.size() < max_pages_) {
      pages_.push_back(Page{});
      return place(pages_.size()-1,w,h,out);
    }
    for (std::size_t i=0; i<pages_.size(); ++i) {
      auto& p=pages_[i];
      if (p.pins || p.generation == std::numeric_limits<std::uint64_t>::max()) continue;
      const auto next=p.generation+1;
      p=Page{};
      p.generation=next;
      return place(i,w,h,out);
    }
    return false;
  }
  bool valid(const Handle& h) const {
    return h.generation && h.page < pages_.size() &&
      pages_[h.page].generation == h.generation;
  }
  bool pin(const Handle& h) {
    if (!valid(h) || pages_[h.page].pins == std::numeric_limits<std::size_t>::max()) return false;
    ++pages_[h.page].pins;
    return true;
  }
  // Each successful pin must have exactly one matching release.
  bool release(const Handle& h) {
    if (!valid(h) || !pages_[h.page].pins) return false;
    --pages_[h.page].pins;
    return true;
  }
private:
  struct Page {
    std::uint64_t generation=1;
    std::size_t pins=0;
    int x=0,y=0,row=0;
  };
  bool place(std::size_t i,int w,int h,Handle& out) {
    auto& p=pages_[i];
    int x=p.x,y=p.y,row=p.row;
    if (w>side_-x) { x=0; y+=row; row=0; }
    if (h>side_-y) return false;
    out=Handle{i,p.generation,x,y,w,h};
    p.x=x+w; p.y=y; p.row=h>row?h:row;
    return true;
  }
  int side_;
  std::size_t page_bytes_=0,max_pages_=0;
  std::vector<Page> pages_;
};

} // namespace ff_gpu
