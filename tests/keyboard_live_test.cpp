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

int main()
{
  SDL_SetMainReady();
  if(SDL_Init(SDL_INIT_VIDEO)!=0) {
    std::fprintf(stderr,"SDL init: %s\n",SDL_GetError());
    return 7;
  }
  const int result=run();
  SDL_Quit();
  if(result) std::fprintf(stderr,"keyboard_live: scenario failed (%d)\n",result);
  return result;
}
