#pragma once
#include <cstddef>
#include <cstdint>

namespace ff_gpu {
struct PerformanceCounters {
  std::uint64_t draw_calls=0, cache_hits=0, cache_misses=0;
  std::uint64_t uploads=0, uploaded_bytes=0, readbacks=0, readback_bytes=0;
  std::uint64_t copied_bytes=0, resident_bytes=0, peak_bytes=0;
};
struct BatchKey {
  // Intern immutable complete state: target/view/clip, shader, page generation,
  // LUT revision and any other state not represented by per-instance attributes.
  std::uint64_t state=0;
  bool barrier=true;
};
// No reordering; dependent effects and other barriers are singleton batches.
// Caller must retain resource pins until each batch is submitted.
template<class KeyAt,class Emit>
void contiguous_batches(std::size_t count, KeyAt key_at, Emit emit) {
  std::size_t begin=0;
  while (begin<count) {
    const auto first=key_at(begin);
    std::size_t end=begin+1;
    if (!first.barrier)
      while (end<count) {
        const auto next=key_at(end);
        if (next.barrier || next.state!=first.state) break;
        ++end;
      }
    emit(begin,end-begin);
    begin=end;
  }
}
} // namespace ff_gpu
