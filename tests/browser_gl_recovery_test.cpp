// WebGL loss epochs, bounded restoration wait and single-use acknowledgement
// in compat/browser.cpp, against a mocked JavaScript boundary.
#include <compat/browser.h>
#include <cassert>

static double now=0;
static int frames=0, lost=0;
static unsigned loss_epoch=0, restored_epoch=0;
static void (*on_wait)()=nullptr;
double emscripten_get_now() { return now; }
void wait_for_frame() { ++frames; now+=16; if(on_wait) on_wait(); }
void yield_to_browser() {}
void show_status(const char*) {}
void first_frame() {}
void set_message(const char*) {}
void pref_written() {}
int gl_context_lost() { return lost; }
int gl_context_restored() { return restored_epoch && restored_epoch==loss_epoch; }
void gl_acknowledge_restored() { lost=0; }
unsigned gl_loss_epoch() { return loss_epoch; }
unsigned gl_restored_epoch() { return restored_epoch; }
int gl_acknowledge_epoch(unsigned e) {
  if(e!=loss_epoch || e!=restored_epoch) return 0;
  lost=0; return 1;
}

static void lose() { lost=1; ++loss_epoch; }
static void restore() { restored_epoch=loss_epoch; }

int main()
{
  assert(browser_gl_wait_for_restoration(1000)==0);   // nothing lost: no wait
  assert(frames==0);
  lose();
  assert(browser_gl_epochs().loss==1 && browser_gl_epochs().restored==0);
  assert(browser_gl_wait_for_restoration(100)==0);    // never restored: bounded by time
  assert(frames>0 && frames<=7);
  assert(!browser_gl_acknowledge_restoration(1));     // not restored yet
  on_wait=[]{ if(frames>=3) restore(); };
  frames=0;
  assert(browser_gl_wait_for_restoration(1000)==1);   // restored while waiting
  on_wait=nullptr;
  assert(browser_gl_context_lost());                  // waiting never acknowledges
  lose();                                             // lost again during rebuild
  assert(!browser_gl_acknowledge_restoration(1));     // stale epoch refused
  assert(browser_gl_context_lost());
  restore();
  assert(browser_gl_acknowledge_restoration(2));
  assert(!browser_gl_acknowledge_restoration(2));     // single use
  assert(!browser_gl_acknowledge_restoration(0));
  assert(browser_gl_wait_for_restoration(1000)==0);   // lost flag cleared
  return 0;
}
