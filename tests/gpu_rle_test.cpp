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
  // A zero-valued fill is covered, and bytes after the terminator are not ours.
  const std::uint8_t fill_zero[]={7,0,1,0,0,0,253,255,0,255,255,42};
  IndexedSprite zero;
  if (!check(decode_sprite(fill_zero,sizeof(fill_zero),3,1,3,zero), "zero fill/trailing bytes") ||
      !check(zero.pixels == std::vector<std::uint8_t>{0,1,0,1,0,1}, "zero fill coverage")) return 1;
  // Mutate fields independently; malformed input must preserve the prior result.
  for (auto field : {0,2,4,6,10,12,15,17}) {
    auto bad=rle;
    bad[field]=(field==12 || field==17) ? 0 : 255;
    if (!check(!decode_sprite(bad.data(),bad.size(),6,2,12,sprite), "malformed word accepted") ||
        !check(sprite.pixels==expected, "malformed word changed output")) return 1;
  }
  if (!check(!decode_sprite(nullptr,rle.size(),6,2,12,sprite), "null input accepted") ||
      !check(!decode_sprite(rle.data(),rle.size(),0,2,12,sprite), "zero width accepted") ||
      !check(!decode_sprite(rle.data(),rle.size(),6,0,12,sprite), "zero height accepted")) return 1;
  // Adjacent literal and fill runs have identical coverage but different
  // legacy scaled write ordering. Preserve the encoded boundary.
  const std::uint8_t adjacent[]={13,0,2,0,0,0,2,0,1,2,0,0,254,255,3,255,255};
  std::vector<SpriteRun> runs;
  if(!check(decode_sprite(adjacent,sizeof(adjacent),4,1,4,sprite,&runs),
            "ordered run decode") ||
     !check(runs.size()==2 && runs[0].row==0 && runs[0].x==0 &&
            runs[0].count==2 && !runs[0].fill && runs[1].row==0 &&
            runs[1].x==2 && runs[1].count==2 && runs[1].fill,
            "ordered run boundaries")) return 1;
  if(!check(!decode_sprite(adjacent,sizeof(adjacent)-1,4,1,4,sprite,&runs),
            "truncated ordered run accepted") ||
     !check(runs.size()==2 && runs[1].x==2 && runs[1].fill,
            "failed decode changed run output")) return 1;
  return 0;
}
