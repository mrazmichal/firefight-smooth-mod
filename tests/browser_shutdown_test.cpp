#include <compat/browser.h>
#include <emscripten/html5_webgl.h>
#include <cassert>
#include <string>

static double now=0;
static int frames=0, polls=0, first=0, statuses=0, prefs=0, lost=0;
static std::string message;
static EMSCRIPTEN_WEBGL_CONTEXT_HANDLE handle=0;
static bool live_lost=false;
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE emscripten_webgl_get_current_context() { return handle; }
int emscripten_is_webgl_context_lost(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE h) { assert(h!=0); return live_lost; }
double emscripten_get_now() { return now; }
static void (*on_wait)()=nullptr;
void wait_for_frame() { ++frames; if(on_wait) on_wait(); }
void yield_to_browser() { ++polls; }
void show_status(const char*) { ++statuses; }
void first_frame() { ++first; }
void set_message(const char* text) { message=text; }
void pref_written() { ++prefs; }
int gl_context_lost() { return lost; }
static unsigned loss_epoch=0, restored_epoch=0;
unsigned gl_loss_epoch() { return loss_epoch; }
unsigned gl_restored_epoch() { return restored_epoch; }
static bool ack_ok=true;
int gl_acknowledge_epoch(unsigned expected) {
  if(!ack_ok || expected!=loss_epoch || expected!=restored_epoch) return 0;
  lost=0;
  return 1;
}
static void check_epochs(unsigned loss,unsigned restored) {
  const auto epochs=browser_gl_epochs();
  assert(epochs.loss==loss && epochs.restored==restored);
}

int main(int argc, char**)
{
  assert(!browser_gl_context_lost());
  check_epochs(0,0);
  assert(!browser_gl_restoration_ready(0));
  assert(!browser_gl_restoration_ready(1));
  browser_status("Starting");
  assert(statuses==1 && frames==1);
  browser_next_frame();
  browser_next_frame();
  assert(first==1 && frames==3);
  now=9;
  browser_poll();
  assert(polls==0);
  now=10;
  browser_poll();
  assert(polls==1);
  handle=1;
  assert(!browser_gl_context_lost());
  if(argc==1) live_lost=true; // live API before event delivery
  else lost=1;               // sticky event with a healthy live context
  assert(browser_gl_context_lost());
  loss_epoch=1; check_epochs(1,0);
  assert(!browser_gl_restoration_ready(1));
  restored_epoch=1; check_epochs(1,1);
  live_lost=true;
  assert(!browser_gl_restoration_ready(1));
  live_lost=false;
  assert(browser_gl_restoration_ready(1));
  assert(browser_gl_context_lost());
  handle=0; lost=0;
  assert(!browser_gl_restoration_ready(1));
  assert(browser_gl_context_lost());
  handle=1;
  loss_epoch=2; check_epochs(2,1);
  assert(!browser_gl_restoration_ready(1));
  assert(!browser_gl_restoration_ready(2));
  restored_epoch=2; check_epochs(2,2);
  assert(!browser_gl_restoration_ready(1));
  assert(browser_gl_restoration_ready(2));
  assert(!browser_gl_restoration_ready(0));
  assert(browser_gl_context_lost());
  assert(!browser_gl_acknowledge_restoration(0));
  assert(!browser_gl_acknowledge_restoration(1));
  live_lost=true;
  assert(!browser_gl_acknowledge_restoration(2));
  live_lost=false;
  ack_ok=false;
  assert(!browser_gl_acknowledge_restoration(2));
  assert(browser_gl_context_lost());
  ack_ok=true; lost=1;
  assert(browser_gl_acknowledge_restoration(2));
  assert(!browser_gl_context_lost());
  assert(!browser_gl_acknowledge_restoration(2));
  // A new live loss can precede event delivery. Old acknowledgment is invalid.
  live_lost=true;
  assert(browser_gl_context_lost());
  live_lost=false;
  assert(!browser_gl_acknowledge_restoration(2));
  assert(browser_gl_context_lost());
  loss_epoch=3; lost=1;
  assert(!browser_gl_acknowledge_restoration(3));
  restored_epoch=3;
  assert(browser_gl_acknowledge_restoration(3));
  assert(!browser_gl_context_lost());
  loss_epoch=4; restored_epoch=4; lost=1;
  assert(browser_gl_context_lost());
  // A restored generation is returned without suspension or acknowledgment.
  assert(browser_gl_wait_for_restoration(100)==4);
  assert(browser_gl_context_lost());
  assert(frames==3);
  restored_epoch=3; live_lost=true;
  const int before=frames;
  on_wait=[] { now+=25; };
  assert(browser_gl_wait_for_restoration(50)==0);
  assert(frames==before+2 && browser_gl_context_lost());
  on_wait=[] { now+=25; restored_epoch=4; live_lost=false; };
  assert(browser_gl_wait_for_restoration(100)==4);
  assert(frames==before+3 && browser_gl_context_lost());
  // A stalled clock still cannot spin indefinitely.
  restored_epoch=3; live_lost=true; on_wait=nullptr;
  assert(browser_gl_wait_for_restoration(100)==0);
  assert(frames==before+603);
  restored_epoch=4; live_lost=false;
  const int shutdown_frames=frames;
  browser_begin_shutdown();
  assert(browser_gl_wait_for_restoration(100)==0);
  assert(!browser_gl_acknowledge_restoration(4));
  assert(browser_gl_context_lost());
  browser_message("WebGL context lost; restart required");
  for(int i=0;i<3;++i) {
    now+=100;
    browser_begin_shutdown();
    browser_next_frame();
    browser_poll();
    browser_status("cleanup");
  }
  assert(first==1 && frames==shutdown_frames && polls==1 && statuses==1);
  assert(message=="WebGL context lost; restart required");
  browser_pref_written();
  assert(prefs==1);
}
