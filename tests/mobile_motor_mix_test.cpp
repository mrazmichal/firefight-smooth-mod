#include "mobile_motor_mix.h"
#include "mobile_mouse_aim.h"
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
  // Mouse emulation: aim can never alter the hull target, even when
  // both sticks point in opposite directions or only the right is held.
  constexpr int q=256;
  const int idle=encode_mouse_aim(-1,q);
  check(is_mouse_aim(idle,q)&&!has_aim(idle,q)&&mouse_aim_angle(idle,q)==-1);
  check(hull_target(0,idle,q)==-1);
  for(int aim=0;aim<q;++aim) {
    const int code=encode_mouse_aim(aim,q);
    check(is_mouse_aim(code,q)&&has_aim(code,q)&&mouse_aim_angle(code,q)==aim);
    check(hull_target(0,code,q)==-1);
    for(int travel=0;travel<q;++travel) {
      check(hull_target(2*q+1+travel,code,q)==travel);
      check(hull_target(2*q+1+travel,idle,q)==travel);
      // Old recordings retain their combat turn priority.
      check(hull_target(2*q+1+travel,aim+1,q)==aim);
      check(hull_target(travel+1,aim+1,q)==aim);
      check(hull_target(q+1+travel,0,q)==-1);
    }
    check(!is_mouse_aim(aim+1,q));
    check(hull_target(aim+1,0,q)==aim);
    check(hull_target(0,aim+1,q)==aim);
  }
  check(!is_mouse_aim(0,q)&&!is_mouse_aim(2*q+2,q));
  std::cout<<"mobile motor mix: OK\n";
}
