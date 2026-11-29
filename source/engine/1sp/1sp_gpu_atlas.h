#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <limits>
#include <unordered_map>
#include "1sp_gpu_rle.h"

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

// Owns packed RG8UI pages. All calls must run on the owning render thread.
// A queued command pins its handle before another cache operation can evict it.
// Page texture contents are overwritten only after pins are released.
class PackedSpriteCache {
public:
  using Handle = AtlasAllocator::Handle;
  using Create = unsigned (*)(int,int);
  using Upload = bool (*)(unsigned,int,int,int,int,const unsigned char*);
  using Free = void (*)(unsigned);
  PackedSpriteCache(int side,int limit,std::size_t budget,Create create,Upload upload,Free release)
    : alloc_(side,limit,budget),create_(create),upload_(upload),free_(release) {}
  PackedSpriteCache(const PackedSpriteCache&)=delete;
  PackedSpriteCache& operator=(const PackedSpriteCache&)=delete;
  ~PackedSpriteCache() { clear(); }
  // Lost context: names belong to the old context, not its replacement.
  // This cache is retired after abandon; construct a new cache to reuse it.
  void abandon() { entries_.clear(); textures_.clear(); retired_=true; }
  void clear() { if(free_) for(auto t:textures_) if(t) free_(t); abandon(); }
  bool get(std::uint64_t id,std::uint64_t revision,const std::uint8_t* data,
           std::size_t size,int w,int h,Handle& out) {
    out={};
    if(retired_) return false;
    auto it=entries_.find(id);
    if(it!=entries_.end() && it->second.revision==revision &&
       it->second.handle.w==w && it->second.handle.h==h &&
       alloc_.valid(it->second.handle)) {
      out=it->second.handle; ++hits_; return true;
    }
    ++misses_;
    if(!create_ || !upload_ || !free_ || w<=0 || h<=0 ||
       w>alloc_.side() || h>alloc_.side()) return false;
    IndexedSprite decoded;
    if(!decode_sprite(data,size,std::size_t(w),std::size_t(h),
                      std::size_t(w)*std::size_t(h),decoded)) return false;
    Handle next;
    if(!alloc_.allocate(w,h,next)) return false;
    // Prune entries only on page reuse, or on mutation of this asset.
    for(auto e=entries_.begin();e!=entries_.end();) {
      if(!alloc_.valid(e->second.handle)) e=entries_.erase(e);
      else ++e;
    }
    if(textures_.size()<=next.page) textures_.resize(next.page+1,0);
    auto& texture=textures_[next.page];
    if(!texture) texture=create_(alloc_.side(),alloc_.side());
    if(!texture || !upload_(texture,next.x,next.y,w,h,decoded.pixels.data())) return false;
    entries_.insert_or_assign(id,Entry{revision,next});
    ++uploads_; uploaded_bytes_+=decoded.pixels.size();
    out=next;
    return true;
  }
  unsigned texture(const Handle& h) const {
    return !retired_ && alloc_.valid(h) && h.page<textures_.size()?textures_[h.page]:0;
  }
  bool pin(const Handle& h) { return texture(h) && alloc_.pin(h); }
  bool release(const Handle& h) { return !retired_ && alloc_.release(h); }
  void invalidate(std::uint64_t id) { entries_.erase(id); }
  std::size_t bytes() const { return retired_?0:alloc_.bytes(); } // reserved page bytes
  std::uint64_t hits() const { return hits_; }
  std::uint64_t misses() const { return misses_; }
  std::uint64_t uploads() const { return uploads_; }
  std::uint64_t uploaded_bytes() const { return uploaded_bytes_; }
private:
  struct Entry { std::uint64_t revision; Handle handle; };
  AtlasAllocator alloc_;
  Create create_;
  Upload upload_;
  Free free_;
  std::vector<unsigned> textures_;
  std::unordered_map<std::uint64_t,Entry> entries_;
  bool retired_=false;
  std::uint64_t hits_=0,misses_=0,uploads_=0,uploaded_bytes_=0;
};
} // namespace ff_gpu
