#pragma once
#include <cstdint>
#include <algorithm>
namespace ff_input {
// Preserve normalized pointer position across presentation changes.
// Clamp before scaling; never emit new game-space or wire values.
inline int remap_pointer(int value,int old_lo,int old_hi,int new_lo,int new_hi) {
  if(new_hi<=new_lo) return new_lo;
  if(old_hi<=old_lo) return int((std::int64_t(new_lo)+new_hi)/2);
  const auto offset=std::int64_t(std::max(old_lo,std::min(value,old_hi-1)))-old_lo;
  return int(std::int64_t(new_lo)+offset*(std::int64_t(new_hi)-new_lo)/(std::int64_t(old_hi)-old_lo));
}
// Invert logical_pointer using the first window point in the requested
// logical cell. Floor in both directions loses a unit at fractional scales.
inline int window_pointer(int value,int lo,int hi,int extent) {
  if(hi<=lo||extent<=0) return lo;
  const auto width=std::int64_t(hi)-lo;
  const auto cell=std::int64_t(std::max(0,std::min(value,extent-1)));
  const auto offset=(cell*width+extent-1)/extent;
  return int(std::int64_t(lo)+std::min(width-1,offset));
}
inline int logical_pointer(int value,int lo,int hi,int extent) {
  if(hi<=lo||extent<=0) return 0;
  const auto offset=std::int64_t(std::max(lo,std::min(value,hi-1)))-lo;
  return int(offset*extent/(std::int64_t(hi)-lo));
}
}
