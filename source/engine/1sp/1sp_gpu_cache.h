// Bounded cache of individual GPU sprite textures (atlas packing is a later step).
#pragma once
#include "1sp_gpu_rle.h"
#include <unordered_map>
#include <climits>

namespace ff_gpu {
class SpriteCache {
public:
  using Create = unsigned (*)(int, int, const unsigned char*);
  using Free = void (*)(unsigned);
  SpriteCache(std::size_t budget, Create create, Free release)
    : budget_(budget), create_(create), release_(release) {}
  SpriteCache(const SpriteCache&) = delete;
  SpriteCache& operator=(const SpriteCache&) = delete;
  ~SpriteCache() { clear(); } // owner must destroy before GL context
  // Stable asset/phase ID and revision supplied by the owner; not a raw pointer.
  // Returned handles remain valid until invalidate/clear. No implicit eviction.
  unsigned get(std::uint64_t id, std::uint64_t revision,
               const std::uint8_t* data, std::size_t size,
               std::size_t w, std::size_t h) {
    failure_ = nullptr;
    auto it = entries_.find(id);
    if (it != entries_.end()) {
      if (it->second.revision == revision && it->second.w == w && it->second.h == h)
        return it->second.texture;
      invalidate(id);
    }
    if (!create_ || !release_ || !w || !h || w > INT_MAX || h > INT_MAX) {
      failure_ = "invalid cache configuration or dimensions"; return 0;
    }
    if (w > (budget_ - used_) / 2 / h) {
      failure_ = "sprite cache byte budget exhausted"; return 0;
    }
    IndexedSprite decoded;
    if (!decode_sprite(data, size, w, h, (budget_ - used_) / 2, decoded)) {
      failure_ = "sprite definition decode failed"; return 0;
    }
    const auto bytes = decoded.pixels.size();
    // Allocate map entry before GL resource, so allocation failure cannot leak texture.
    auto inserted = entries_.emplace(id, Entry{revision,w,h,bytes,0}).first;
    unsigned texture = create_(int(w), int(h), decoded.pixels.data());
    if (!texture) { entries_.erase(inserted); failure_ = "sprite texture creation failed"; return 0; }
    inserted->second.texture = texture;
    used_ += bytes;
    return texture;
  }
  void invalidate(std::uint64_t id) {
    auto it = entries_.find(id);
    if (it == entries_.end()) return;
    release_(it->second.texture);
    used_ -= it->second.bytes;
    entries_.erase(it);
  }
  void clear() {
    for (const auto& entry : entries_) release_(entry.second.texture);
    abandon();
  }
  // Context lost: old GL names must never be deleted in the replacement context.
  void abandon() { entries_.clear(); used_ = 0; }
  std::size_t bytes() const { return used_; }
  std::size_t budget() const { return budget_; }
  const char* failure() const { return failure_; }
private:
  struct Entry { std::uint64_t revision; std::size_t w,h,bytes; unsigned texture; };
  std::unordered_map<std::uint64_t,Entry> entries_;
  std::size_t budget_, used_ = 0;
  const char* failure_ = nullptr;
  Create create_;
  Free release_;
};
} // namespace ff_gpu
