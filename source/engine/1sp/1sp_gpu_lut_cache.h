#pragma once
#include "1sp_lut.h"
#include <array>
#include <unordered_map>

namespace ff_gpu {
// Context-local row allocation. Row zero is a transient overflow slot; live
// versions in the other rows are never evicted. Dead owners are reclaimed on
// demand. A command retains its immutable version until submission.
template<std::size_t Rows=512>
class LutAtlasCache {
  static_assert(Rows>1,"LUT atlas needs a transient row and a resident row");
  struct Entry {
    std::uint64_t id=0;
    std::weak_ptr<const ff_render::LutVersion> version;
  };
  std::array<Entry,Rows> entries_{};
  std::unordered_map<std::uint64_t,unsigned> slots_;
public:
  struct Result { unsigned row; bool upload; };
  Result resolve(const ff_render::LutHandle& version) {
    if(!version || version->bytes.size()!=256 || !version->id)
      throw std::logic_error("invalid small LUT resource");
    const auto it=slots_.find(version->id);
    if(it!=slots_.end()) {
      auto& entry=entries_[it->second];
      if(entry.version.lock()==version) return {it->second,false};
      entry.version=version;
      return {it->second,true};
    }
    for(unsigned row=1;row<Rows;++row) {
      auto& entry=entries_[row];
      if(!entry.version.expired()) continue;
      if(entry.id) slots_.erase(entry.id);
      entry=Entry{};
      slots_.emplace(version->id,row);
      entry.id=version->id;
      entry.version=version;
      return {row,true};
    }
    // Preserve correctness even with more simultaneously live LUTs than rows.
    return {0,true};
  }
  void clear() { slots_.clear(); entries_={}; }
  std::size_t resident() const {
    std::size_t n=0;
    for(unsigned row=1;row<Rows;++row)
      if(!entries_[row].version.expired()) ++n;
    return n;
  }
};
} // namespace ff_gpu
