#pragma once
// Drawing only. Include after headers.h; no new simulation fields or clocks.
namespace visual_fade {
inline double clamp(double t) { return t<0?0:t>1?1:t; }
inline double fraction() { return clamp(Smooth::weather_fraction()); }
inline bool enabled(Screen& screen) {
  return Smooth::active() && Smooth::high_fps_enabled() && screen.fade_available();
}
// Original strict 'time > threshold' phase transitions are quantized to ticks.
inline double period(int threshold) {
  const int tick=KbdStat::time();
  return tick>0 && threshold>=0?double(threshold/tick+1)*tick:0;
}
inline double elapsed(int timer) { return timer+KbdStat::time()*fraction(); }
inline double progress(int timer,int threshold) {
  const double p=period(threshold);
  return p>0?clamp(elapsed(timer)/p):0;
}
inline double stages(int stage,int count,int timer,int threshold) {
  return clamp((stage+progress(timer,threshold))/count);
}
inline unsigned opacity(double t,unsigned peak=255) {
  return static_cast<unsigned>(clamp(t)*peak+0.5);
}
// Time until a particle's last simulation update, expressed in the same
// simulation units as its own lifetime counter. No new lifetime state.
inline unsigned final_tick(int remaining) {
  const int tick=KbdStat::time();
  return tick>0?opacity((remaining-tick*fraction())/tick):255;
}
// Mask phases keep the original destination LUT, including its exact endpoints.
inline void mask_next(Screen& screen,int x,int y,Sprite& sprite,int phase,int next,Tool& tool,double t) {
  if(phase==next) { screen.shape_fade(x,y,sprite,phase,tool,255); return; }
  screen.shape_fade(x,y,sprite,phase,tool,opacity(1-t));
  if(next>=0 && next<sprite.phases) screen.shape_fade(x,y,sprite,next,tool,opacity(t));
}
// Layered indexed fade: both sprites retain their coverage and the original
// palette. No render target, readback or extra pass.
inline void pair(Screen& screen,int x,int y,Sprite& from,int oldPhase,
                 Sprite& to,int newPhase,double t,unsigned peak=255) {
  if(&from==&to && oldPhase==newPhase) {
    screen.put_fade(x,y,from,oldPhase,peak); return;
  }
  screen.put_fade(x,y,from,oldPhase,opacity(1-t,peak));
  screen.put_fade(x,y,to,newPhase,opacity(t,peak));
}
}
