#pragma once
#include <cstddef>
#include <stdexcept>
namespace ff_flic {
using byte=unsigned char;
using word=unsigned short;
using std::size_t;
// Validate compressed input before reading or writing each packet.
struct FlicReader {
  const byte* p;
  size_t left;
  byte next() {
    if(!left) throw std::runtime_error("truncated FLC packet");
    --left;
    return *p++;
  }
  word next_word() {
    const unsigned lo=next();
    return word(lo | (unsigned(next())<<8));
  }
};

inline void decode_palette(const byte* buf,size_t size,void* palette,bool full)
{
  FlicReader in{buf,size};
  byte* pal=(byte*)palette;
  unsigned pos=0;
  const unsigned packets=in.next_word();
  for(unsigned i=0;i<packets;++i) {
    pos+=in.next();
    unsigned count=in.next();
    if(!count) count=256;
    if(pos>256 || count>256-pos || in.left<count*3)
      throw std::runtime_error("invalid FLC palette packet");
    for(unsigned j=0;j<count*3;++j) {
      const byte value=in.next();
      pal[pos*3+j]=full?byte(value>>2):value;
    }
    pos+=count;
  }
}

inline void decode_brun(const byte* buf,size_t size,void* screen,unsigned width,unsigned row_cnt)
{
  FlicReader in{buf,size};
  for(unsigned row=0;row<row_cnt;++row) {
    byte* dst=(byte*)screen+size_t(row)*width;
    in.next(); // original decoder uses row width, not packet count
    unsigned x=0;
    while(x<width) {
      const unsigned len=in.next();
      const unsigned count=len&128?256-len:len;
      if(count>width-x) throw std::runtime_error("FLC BRUN exceeds row");
      if(len&128) {
        for(unsigned i=0;i<count;++i) dst[x++]=in.next();
      } else {
        const byte color=in.next();
        for(unsigned i=0;i<count;++i) dst[x++]=color;
      }
    }
  }
}

inline void decode_delta_fli(const byte* buf,size_t size,void* screen,unsigned width,unsigned height)
{
  FlicReader in{buf,size};
  const unsigned first=in.next_word(),rows=in.next_word();
  if(first>height || rows>height-first) throw std::runtime_error("FLI delta exceeds height");
  for(unsigned row=0;row<rows;++row) {
    byte* dst=(byte*)screen+size_t(first+row)*width;
    unsigned x=0;
    const unsigned packets=in.next();
    for(unsigned j=0;j<packets;++j) {
      x+=in.next();
      const unsigned len=in.next();
      const unsigned count=len&128?256-len:len;
      if(x>width || count>width-x) throw std::runtime_error("FLI delta exceeds row");
      if(len&128) {
        const byte color=in.next();
        for(unsigned i=0;i<count;++i) dst[x++]=color;
      } else {
        for(unsigned i=0;i<count;++i) dst[x++]=in.next();
      }
    }
  }
}

inline void decode_delta_flc(const byte* data,size_t size,void* screen,unsigned width,unsigned height)
{
  FlicReader in{data,size};
  unsigned rows=in.next_word(),y=0;
  if(rows>height) throw std::runtime_error("FLC delta exceeds height");
  while(rows) {
    unsigned op=in.next_word();
    // Negative words are line skips or last-pixel opcodes.
    while(op&0x8000) {
      if(op&0x4000) {
        const unsigned skip=65536-op;
        if(y>height || skip>height-y) throw std::runtime_error("FLC delta line skip exceeds height");
        y+=skip;
      } else {
        if(y>=height || !width) throw std::runtime_error("invalid FLC last pixel");
        ((byte*)screen)[size_t(y)*width+width-1]=byte(op);
      }
      op=in.next_word();
    }
    if(y>=height) throw std::runtime_error("FLC delta exceeds height");
    byte* dst=(byte*)screen+size_t(y)*width;
    unsigned x=0;
    for(unsigned j=0;j<op;++j) {
      x+=in.next();
      const unsigned len=in.next();
      const unsigned count=2*(len&128?256-len:len);
      if(x>width || count>width-x) throw std::runtime_error("FLC delta exceeds row");
      if(len&128) {
        const byte a=in.next(),b=in.next();
        for(unsigned i=0;i<count;i+=2) { dst[x++]=a; dst[x++]=b; }
      } else {
        for(unsigned i=0;i<count;++i) dst[x++]=in.next();
      }
    }
    ++y;
    --rows;
  }
}


}
