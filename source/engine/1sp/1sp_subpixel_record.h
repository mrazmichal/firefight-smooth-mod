#ifndef FF_1SP_SUBPIXEL_RECORD_H
#define FF_1SP_SUBPIXEL_RECORD_H

#include "1sp_subpixel.h"
#include <array>
#include <cstddef>
#include <vector>

namespace ff_subpixel {

// All positions are source framebuffer pixels. The residual is geometry translation.
struct Target {
  const std::uint8_t* data;
  int width,height,pitch;
  double dx,dy;
};

// Four RGBA32I texels per command. Keep this layout synchronized with the GPU shader.
// rect: x,y,w,h; clip: left,top,right,bottom (exclusive);
// params: fixed dx, fixed dy, pixel offset (-1 = uniform), sprite block scale;
// effect: operation, LUT byte offset, uniform source, reserved.
struct Command {
  std::array<std::int32_t,4> rect,clip,params,effect;
};
static_assert(sizeof(Command)==64,"GPU command layout");

struct Frame {
  int width=0,height=0,tiles_x=0,tiles_y=0;
  static constexpr int tile_size=16;
  std::vector<std::uint8_t> base, reference, tables;
  std::vector<std::uint16_t> pixels;  // bit 8: coverage; low byte: source index
  std::vector<Command> commands;
  std::vector<std::uint32_t> bins, refs; // pairs (start,count); ordered command indices
  std::uint8_t sample(double x,double y,bool fractional=true) const;
  bool build_bins();
};

struct Statistics {
  unsigned attempted=0, matched=0, presented=0, fallback=0;
  unsigned bitmap_reuses=0, peak_bitmap_pixels=0;
};
void reset_statistics();
Statistics statistics();
void note_presented(bool success);
void set_backend_available(bool enabled);
bool backend_available();
bool begin(const Target& root);
void finish(const Target& root);
void cancel();
bool active();
bool ready();
const Frame& frame();
const char* failure_reason();
void invalidate(const Target& target,const char* why);

// Capture a uniform rectangle or a legacy RLE sprite, while the original renderer
// still draws its reference framebuffer. The old blitter operation numbers are 0..7.
void rectangle(const Target&,int x,int y,int w,int h,Operation,std::uint8_t src,
               const std::uint8_t* table=nullptr);
void sprite(const Target&,int x,int y,int w,int h,int block,bool vmirror,
            const std::uint8_t* definition,int blitter_op,const std::uint8_t* uses);
void copy(const Target& dst,int x,int y,int w,int h,const std::uint8_t* src,int src_pitch,
          int transparent=-1);
void font(const std::uint8_t* p,int pitch,const unsigned short* rows,int height,int block,
          std::uint8_t ink);

} // namespace ff_subpixel
#endif
