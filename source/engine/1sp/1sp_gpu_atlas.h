// CPU-only skyline allocator. No rotation, padding or relocation.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
namespace ff_gpu {
class Skyline {
  struct Node { int x,y,w; };
  int size_;
  std::vector<Node> nodes_;
public:
  struct Position { int x=0,y=0; };
  explicit Skyline(int size=2048):size_(size) { reset(); }
  void reset() { nodes_.assign(1,Node{0,0,size_}); }
  bool insert(int w,int h,Position& pos) {
    if(w<=0 || h<=0 || w>size_ || h>size_) return false;
    int bx=-1,by=size_+1;
    std::int64_t bestWaste=0;
    for(std::size_t i=0;i<nodes_.size();++i) {
      const int x=nodes_[i].x;
      if(x>size_-w) break;
      int y=0,remaining=w;
      std::int64_t occupied=0;
      for(std::size_t j=i;remaining>0 && j<nodes_.size();++j) {
        const int span=std::min(remaining,nodes_[j].w);
        y=std::max(y,nodes_[j].y);
        occupied+=std::int64_t(span)*nodes_[j].y;
        remaining-=span;
      }
      if(remaining || y>size_-h) continue;
      const auto waste=std::int64_t(y)*w-occupied;
      if(y<by || (y==by && waste<bestWaste)) {
        bx=x; by=y; bestWaste=waste;
      }
    }
    if(bx<0) return false;
    std::vector<Node> next;
    next.reserve(nodes_.size()+2);
    auto add=[&](Node n) {
      if(!n.w) return;
      if(!next.empty() && next.back().y==n.y) next.back().w+=n.w;
      else next.push_back(n);
    };
    bool inserted=false;
    for(const auto& n:nodes_) {
      const int end=n.x+n.w;
      if(end<=bx || n.x>=bx+w) { add(n); continue; }
      if(n.x<bx) add({n.x,n.y,bx-n.x});
      if(!inserted) { add({bx,by+h,w}); inserted=true; }
      if(end>bx+w) add({bx+w,n.y,end-bx-w});
    }
    nodes_.swap(next);
    pos={bx,by};
    return true;
  }
};
} // namespace ff_gpu
