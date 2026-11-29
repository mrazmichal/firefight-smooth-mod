#include "1sp_gpu_rle.h"
#include <iostream>
#include <vector>
using namespace ff_gpu;
int main()
{
  // Row 0: skip 1, literal [0,7], skip 1, fill [9,9].
  // Row 1: entirely transparent.
  const std::vector<std::uint8_t> rle = {
    13,0, 2,0, 1,0, 2,0, 0,7, 1,0, 254,255, 9,
    0,0, 255,255
  };
  IndexedSprite sprite;
  const std::vector<std::uint8_t> expected = {
    0,0, 0,1, 7,1, 0,0, 9,1, 9,1,
    0,0, 0,0, 0,0, 0,0, 0,0, 0,0
  };
  auto check = [](bool ok, const char* msg) {
    if (!ok) std::cerr << msg << '\n';
    return ok;
  };
  if (!check(decode_sprite(rle.data(), rle.size(), 6, 2, 12, sprite), "valid RLE") ||
      !check(sprite.width == 6 && sprite.height == 2 && sprite.pixels == expected, "index/coverage mismatch"))
    return 1;
  for (std::size_t n = 0; n < rle.size(); ++n)
    if (!check(!decode_sprite(rle.data(), n, 6, 2, 12, sprite), "truncated definition accepted"))
      return 1;
  if (!check(!decode_sprite(rle.data(), rle.size(), 5, 2, 12, sprite), "row overflow accepted") ||
      !check(!decode_sprite(rle.data(), rle.size(), 6, 2, 11, sprite), "budget ignored") ||
      !check(!decode_sprite(rle.data(), rle.size(), 6, 1, 12, sprite), "wrong height accepted") ||
      !check(sprite.width == 6 && sprite.height == 2 && sprite.pixels == expected, "failure changed output"))
    return 1;
  auto malformed = rle;
  malformed[6] = 0; // zero count: not produced by legacy encoder
  if (!check(!decode_sprite(malformed.data(), malformed.size(), 6, 2, 12, sprite), "zero run accepted"))
    return 1;
  return 0;
}
