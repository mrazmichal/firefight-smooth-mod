// Temporary R5 gameplay diagnostic; independent of surface ownership.
#pragma once
class Screen;
void gpu_demo_begin();
void gpu_demo_end();
bool gpu_demo_enabled();
void gpu_demo_object(Screen& screen, long long x, long long y,
                     long long cx, long long cy, int ax, int ay);
void gpu_demo_object_end();
bool gpu_demo_capture(const Screen& screen, int x, int y, int l, int u,
                      int w, int h, double& world_x, double& world_y);
void gpu_demo_submit(double x, double y, int w, int h,
                     const unsigned char* indices, const unsigned char* mask);
