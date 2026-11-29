// R6 terrain-only diagnostic adapter; no simulation ownership.
#pragma once
#include <stddef.h>
void gpu_terrain_begin(int mode,int w,int h,unsigned color);
void gpu_terrain_scope(int enabled,double residual_x=0,double residual_y=0);
void gpu_terrain_reset_residual();
void gpu_terrain_end();
void gpu_terrain_background(double delta_x,double delta_y,int pixels_per_unit,int rounded_x,int rounded_y,int margin);
void gpu_terrain_cancel();
void gpu_terrain_clear(unsigned color);
void gpu_terrain_invalidate(const unsigned char* base);
void gpu_terrain_sprite(const unsigned char* base,size_t size,const unsigned char* def,
  int w,int h,int flip,int x,int y,int k,int mode,const unsigned char* lut);
bool gpu_terrain_present(const unsigned* palette,int out_w,int out_h,int x,int y,int w,int h);
