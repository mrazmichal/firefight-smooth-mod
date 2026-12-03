// Bounded cache of individual GPU sprite textures (atlas packing is a later step).
#pragma once
#include "1sp_gpu_rle.h"
#include <unordered_map>
#include <list>
#include <climits>

namespace ff_gpu {
class SpriteCache {
public:
  using Create = unsigned (*)(int, int, const unsigned char*);
  using Free = void (*)(unsigned);
  SpriteCache(std::size_t budget, Create create, Free release, bool evict=false)
    : budget_(budget), evict_(evict), create_(create), release_(release) {}
  SpriteCache(const SpriteCache&) = delete;
  SpriteCache& operator=(const SpriteCache&) = delete;
  ~SpriteCache() { clear(); } // owner must destroy before GL context
  // Stable asset/phase ID and revision supplied by the owner; not a raw pointer.
  // Default handles remain valid until invalidate/clear. With eviction enabled,
  // the caller must consume a handle before the next get (no queued users).
  unsigned get(std::uint64_t id, std::uint64_t revision,
               const std::uint8_t* data, std::size_t size,
               std::size_t w, std::size_t h) {
    failure_ = nullptr;
    auto it = entries_.find(id);
    if (it != entries_.end()) {
      if (it->second.revision == revision && it->second.w == w && it->second.h == h) {
        recent_.splice(recent_.begin(),recent_,it->second.recent);
        return it->second.texture;
      }
      invalidate(id);
    }
    if (!create_ || !release_ || !w || !h || w > INT_MAX || h > INT_MAX) {
      failure_ = "invalid cache configuration or dimensions"; return 0;
    }
    const auto available=evict_?budget_:budget_-used_;
    if (w > available / 2 / h) {
      failure_ = "sprite cache byte budget exhausted"; return 0;
    }
    IndexedSprite decoded;
    if (!decode_sprite(data, size, w, h, available / 2, decoded)) {
      failure_ = "sprite definition decode failed"; return 0;
    }
    const auto bytes = decoded.pixels.size();
    // Decode before evicting: malformed input must not discard unrelated assets.
    while(bytes>budget_-used_) invalidate(recent_.back());
    // Allocate bookkeeping before GL resource, so allocation failure cannot leak texture.
    recent_.push_front(id);
    decltype(entries_)::iterator inserted;
    try {
      inserted=entries_.emplace(id,Entry{revision,w,h,bytes,0,recent_.begin()}).first;
    } catch(...) { recent_.pop_front(); throw; }
    unsigned texture = create_(int(w), int(h), decoded.pixels.data());
    if (!texture) {
      recent_.pop_front(); entries_.erase(inserted);
      failure_ = "sprite texture creation failed"; return 0;
    }
    inserted->second.texture = texture;
    used_ += bytes;
    return texture;
  }
  void invalidate(std::uint64_t id) {
    auto it = entries_.find(id);
    if (it == entries_.end()) return;
    release_(it->second.texture);
    used_ -= it->second.bytes;
    recent_.erase(it->second.recent);
    entries_.erase(it);
  }
  void clear() {
    for (const auto& entry : entries_) release_(entry.second.texture);
    abandon();
  }
  // Context lost: old GL names must never be deleted in the replacement context.
  void abandon() { entries_.clear(); recent_.clear(); used_ = 0; }
  std::size_t bytes() const { return used_; }
  std::size_t budget() const { return budget_; }
  const char* failure() const { return failure_; }
private:
  struct Entry {
    std::uint64_t revision; std::size_t w,h,bytes; unsigned texture;
    std::list<std::uint64_t>::iterator recent;
  };
  std::list<std::uint64_t> recent_;
  std::unordered_map<std::uint64_t,Entry> entries_;
  std::size_t budget_, used_ = 0;
  bool evict_;
  const char* failure_ = nullptr;
  Create create_;
  Free release_;
};
} // namespace ff_gpu
