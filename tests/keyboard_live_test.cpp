// Real SDL queue and the engine's read-only keyboard snapshot entry point.
#define SDL_MAIN_HANDLED
#include "1ee_hdrs.h"
#include <SDL.h>
#include <cstdio>

static int run()
{
  // The dummy driver intentionally supplies no keyboard focus.
  if(SDL_GetKeyboardFocus()!=nullptr) return 1;
  SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
  const int queued=Eem::queued();
  const Uint32 types[]={SDL_KEYDOWN,SDL_KEYUP,SDL_KEYDOWN};
  const SDL_Scancode scans[]={SDL_SCANCODE_A,SDL_SCANCODE_A,SDL_SCANCODE_RIGHT};
  for(int i=0;i<3;++i) {
    SDL_Event event{};
    event.type=types[i];
    event.key.state=types[i]==SDL_KEYDOWN?SDL_PRESSED:SDL_RELEASED;
    event.key.keysym.scancode=scans[i];
    if(SDL_PushEvent(&event)!=1) return 2;
  }
  for(int i=0;i<64;++i) {
    if(Kbd::live_scan(0x1e)||Kbd::live_scan(0x4d)||
       Kbd::live_scan(0xcd,false)||Kbd::live_scan(0)) return 3;
    if(Eem::queued()!=queued) return 4;
  }
  // Inspect the entire SDL queue, without pumping OS events.
  SDL_Event events[4]{};
  const int n=SDL_PeepEvents(events,4,SDL_GETEVENT,SDL_FIRSTEVENT,SDL_LASTEVENT);
  if(n!=3) return 5;
  for(int i=0;i<3;++i)
    if(events[i].type!=types[i]||events[i].key.keysym.scancode!=scans[i]||
       events[i].key.state!=(types[i]==SDL_KEYDOWN?SDL_PRESSED:SDL_RELEASED)) return 6;
  return 0;
}

// Exercise the real viewport conversion and a mixed SDL mouse queue.
static int mouse_and_virtual_peek()
{
  int x=-1,y=-1;
  Mouse::set_ex_param(nullptr,0,0);
  Mouse::live_xy(&x,&y);
  if(x!=0||y!=0) return 8;
  RECT viewport={100,50,740,450};
  Mouse::set_ex_param(&viewport,320,200);
  Mouse::live_xy(&x,&y);
  if(x!=160||y!=100) return 9;
  Mouse::goto_xy(37,149);
  SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
  SDL_Event motion{},button{};
  motion.type=SDL_MOUSEMOTION;
  motion.motion.x=512; motion.motion.y=101;
  button.type=SDL_MOUSEBUTTONDOWN;
  button.button.button=SDL_BUTTON_LEFT;
  button.button.state=SDL_PRESSED;
  if(SDL_PushEvent(&motion)!=1||SDL_PushEvent(&button)!=1) return 10;
  const int queued=Eem::queued();
  for(int i=0;i<64;++i) {
    Mouse::live_xy(&x,&y);
    if(x!=37||y!=149) return 11;
    if(Vkey::live_is(0)||Vkey::live_is(-1)||Vkey::live_is(1)) return 12;
    if(Eem::queued()!=queued) return 13;
  }
  SDL_Event events[3]{};
  const int n=SDL_PeepEvents(events,3,SDL_GETEVENT,SDL_FIRSTEVENT,SDL_LASTEVENT);
  if(n!=2||events[0].type!=SDL_MOUSEMOTION||events[0].motion.x!=512||
     events[0].motion.y!=101||events[1].type!=SDL_MOUSEBUTTONDOWN||
     events[1].button.button!=SDL_BUTTON_LEFT||events[1].button.state!=SDL_PRESSED)
    return 14;
  Mouse::set_ex_param(nullptr,0,0);
  Mouse::live_xy(&x,&y);
  if(x!=0||y!=0) return 15;
  return 0;
}

int main()
{
  SDL_SetMainReady();
  if(SDL_Init(SDL_INIT_VIDEO)!=0) {
    std::fprintf(stderr,"SDL init: %s\n",SDL_GetError());
    return 7;
  }
  int result=run();
  if(!result) result=mouse_and_virtual_peek();
  SDL_Quit();
  if(result) std::fprintf(stderr,"keyboard_live: scenario failed (%d)\n",result);
  return result;
}
