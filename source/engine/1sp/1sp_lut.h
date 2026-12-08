#pragma once
// Immutable LUT versions shared by commands. CPU artwork still uses the original
// palette indices; publication copies only once per changed table, not per draw.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

namespace ff_render {
// Semantic description retained alongside the legacy index table.
enum class RgbEffectKind { unknown, brightness, tint, gradient, transparency };
struct RgbEffect {
  RgbEffectKind kind=RgbEffectKind::unknown;
  float power=0, r=0, g=0, b=0, r2=0, g2=0, b2=0;
};
struct LutVersion {
  std::uint64_t id, revision;
  std::vector<std::uint8_t> bytes;
  LutVersion(std::uint64_t i,std::uint64_t r,const std::uint8_t* p,std::size_t n)
    :id(i),revision(r),bytes(p,p+n) {}
};
using LutHandle=std::shared_ptr<const LutVersion>;

// Fixed IDs occupy the low 32 bits; automatic IDs are never recycled.
// Revisions are process-unique, including recreation of a fixed-ID object.
inline std::uint64_t lut_token() {
  static std::atomic<std::uint64_t> next{std::uint64_t(1)<<32};
  return next.fetch_add(1,std::memory_order_relaxed);
}
class LutState {
  mutable std::uint64_t id_=0;
  mutable LutHandle published_;
  RgbEffect rgb_;
public:
  LutState()=default;
  // Copying a Tool copies its bytes, not its identity or published version.
  LutState(const LutState& other):rgb_(other.rgb_) {}
  LutState& operator=(const LutState& other) {
    if(this!=&other) { changed(); rgb_=other.rgb_; }
    return *this;
  }
  void identify(std::uint64_t id) {
    if(!id || id>0xffffffffu) throw std::logic_error("invalid fixed LUT ID");
    if(id_!=id) { id_=id; published_.reset(); }
  }
  void changed() { published_.reset(); rgb_={}; }
  void describe(RgbEffect effect) { published_.reset(); rgb_=effect; }
  RgbEffect effect() const { return rgb_; }
  LutHandle view(const std::uint8_t* p,std::size_t n) const {
    if(!p || (n!=256 && n!=65536)) throw std::logic_error("invalid LUT size");
    if(!published_) {
      if(!id_) id_=lut_token();
      published_=std::make_shared<const LutVersion>(id_,lut_token(),p,n);
    }
    return published_;
  }
};
} // namespace ff_render
