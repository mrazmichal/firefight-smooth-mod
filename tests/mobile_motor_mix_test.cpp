#include "mobile_motor_mix.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
using namespace FFMobile;
static void check(bool ok) {if(!ok) {std::cerr<<"motor mix invariant failed\n";std::exit(1);}}
int main() {
  for(int forward : {18,36}) {
    const int side=forward==18?190:200;
    auto straight=motor_mix(one,0,forward,side);
    auto lateral=motor_mix(0,-one,forward,side);
    check(straight.forward==one&&straight.side==0);
    check(lateral.forward==0&&lateral.side==one);
    auto diagonal=motor_mix(46341,46341,forward,side);
    check(diagonal.forward>=one-500&&diagonal.side<one/4);
    for(int angle=0;angle<3600;++angle) {
      double theta=angle*3.14159265358979323846/1800;
      int f=static_cast<int>(std::lround(one*std::cos(theta)));
      int s=static_cast<int>(std::lround(one*std::sin(theta)));
      auto mix=motor_mix(f,s,forward,side);
      check(mix.forward>=0&&mix.forward<=one&&mix.side>=0&&mix.side<=one);
      double fx=double(mix.forward)*forward/one;
      double sx=double(mix.side)*side/one;
      check(std::hypot(fx,sx)<=side+0.01);
      if(fx||sx) check(std::abs(std::atan2(sx,fx)-std::atan2(std::abs(s),std::abs(f)))<0.001);
      auto reverse=motor_mix(-f,-s,forward,side);
      check(reverse.forward==mix.forward&&reverse.side==mix.side);
    }
  }
  check(scaled(-100,one/2)==-50);
  std::cout<<"mobile motor mix: OK\n";
}
