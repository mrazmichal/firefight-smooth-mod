#include "1sp_visual_phase.h"
#include <cassert>
#include <limits>
using namespace ff_render;

int main() {
  PredictionEligibility p;
  assert(!prediction_allowed(p));
  p.requested=p.timed=p.consecutive=p.local_ship=p.focused=p.supported_motion=true;
  p.tick_duration=0.033;
  assert(prediction_allowed(p));
  p.elapsed=p.tick_duration;
  assert(prediction_allowed(p));
  p.elapsed=std::nextafter(p.tick_duration,1.0);
  assert(!prediction_allowed(p));
  p.elapsed=-0.01;
  assert(!prediction_allowed(p));
  p.elapsed=0.01;
  for(auto flag : {&PredictionEligibility::demo,&PredictionEligibility::network,
                   &PredictionEligibility::paused,&PredictionEligibility::menu}) {
    p.*flag=true; assert(!prediction_allowed(p)); p.*flag=false;
  }
  for(auto flag : {&PredictionEligibility::requested,&PredictionEligibility::timed,
                   &PredictionEligibility::consecutive,&PredictionEligibility::local_ship,
                   &PredictionEligibility::focused,&PredictionEligibility::supported_motion}) {
    p.*flag=false; assert(!prediction_allowed(p)); p.*flag=true;
  }
  const double nan=std::numeric_limits<double>::quiet_NaN();
  const double inf=std::numeric_limits<double>::infinity();
  for(double invalid : {nan,inf,-inf}) {
    p.elapsed=invalid;
    assert(!prediction_allowed(p));
    assert(prediction_fraction(invalid,1)==0);
    assert(prediction_fraction(1,invalid)==0);
    assert(prediction_position(10,20,invalid)==10);
  }
  p.elapsed=0;
  for(double invalid : {0.0,-1.0,nan,inf,-inf}) {
    p.tick_duration=invalid;
    assert(!prediction_allowed(p));
  }
  assert(prediction_fraction(-1,1)==0);
  assert(prediction_fraction(1,0)==0);
  assert(prediction_fraction(2,1)==1);
  assert(prediction_fraction(0.25,1)==0.25);
  assert(prediction_position(-65536,65536,0.25)==-32768);
  assert(prediction_position(65536,-65536,0.25)==32768);
  assert(prediction_position(10,20,-1)==10);
  assert(prediction_position(10,20,2)==20);
  for(double f : {0.0,0.25,0.5,0.75,1.0}) {
    assert(prediction_position(65536,131072,f)-
           prediction_position(-65536,0,f)==131072);
  }
}
