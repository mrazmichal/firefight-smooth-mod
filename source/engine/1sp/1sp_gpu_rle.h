// Indexed sprite decoding for GPU textures; independent of GL and engine state.
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace ff_gpu {
// Preserve original run boundaries on request. Adjacent literal and fill
// runs cannot be merged for ordered shadow copies at non-unit scale.
struct SpriteRun {
  std::size_t row, x, count;
  bool fill;
};
struct IndexedSprite {
  std::size_t width = 0, height = 0;
  std::vector<std::uint8_t> pixels; // interleaved index and coverage (0 or 1)
};

// Decode exactly height rows and a terminator from a bounded legacy RLE span.
// Trailing bytes may belong to other definitions. On malformed input out is unchanged.
// max_pixels is an explicit caller-supplied allocation budget.
inline bool decode_sprite(const std::uint8_t* data, std::size_t size,
                          std::size_t width, std::size_t height,
                          std::size_t max_pixels, IndexedSprite& out,
                          std::vector<SpriteRun>* ordered_runs=nullptr)
{
  if (!data || !width || !height || height > size / 2 ||
      width > max_pixels / height ||
      width > std::numeric_limits<std::size_t>::max() / 2 / height)
    return false;
  IndexedSprite next;
  std::vector<SpriteRun> next_runs;
  next.width = width;
  next.height = height;
  next.pixels.assign(width * height * 2, 0);
  std::size_t pos = 0;
  auto word = [&](std::size_t end, unsigned& v) {
    if (pos > end || end - pos < 2) return false;
    v = unsigned(data[pos]) | (unsigned(data[pos + 1]) << 8);
    pos += 2;
    return true;
  };
  for (std::size_t y = 0; y < height; ++y) {
    unsigned len;
    if (!word(size, len) || len >= 0x8000 || len > size - pos)
      return false;
    if (!len) continue;
    const std::size_t end = pos + len;
    unsigned runs;
    if (!word(end, runs) || !runs || runs >= 0x8000) return false;
    std::size_t x = 0;
    for (unsigned r = 0; r < runs; ++r) {
      unsigned skip, raw;
      if (!word(end, skip) || !word(end, raw) ||
          skip >= 0x8000 || skip > width - x || !raw)
        return false;
      x += skip;
      const bool fill = raw >= 0x8000;
      const unsigned count = fill ? 0x10000u - raw : raw;
      if (count > width - x || (fill ? 1u : count) > end - pos)
        return false;
      if (ordered_runs) next_runs.push_back({y,x,count,fill});
      for (unsigned i = 0; i < count; ++i) {
        const std::size_t p = 2 * (y * width + x++);
        next.pixels[p] = data[pos + (fill ? 0 : i)];
        next.pixels[p + 1] = 1;
      }
      pos += fill ? 1u : count;
    }
    if (pos != end) return false;
  }
  unsigned marker;
  if (!word(size, marker) || marker != 0xffff) return false;
  out = std::move(next);
  if (ordered_runs) *ordered_runs = std::move(next_runs);
  return true;
}
} // namespace ff_gpu
