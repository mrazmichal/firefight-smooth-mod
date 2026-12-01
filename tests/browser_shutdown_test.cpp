#include <compat/browser.h>
#include <cassert>
#include <string>

static double now=0;
static int frames=0, polls=0, first=0, statuses=0, prefs=0, lost=0;
static std::string message;
double emscripten_get_now() { return now; }
void wait_for_frame() { ++frames; }
void yield_to_browser() { ++polls; }
void show_status(const char*) { ++statuses; }
void first_frame() { ++first; }
void set_message(const char* text) { message=text; }
void pref_written() { ++prefs; }
int gl_context_lost() { return lost; }

int main()
{
  assert(!browser_gl_context_lost());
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
  lost=1;
  assert(browser_gl_context_lost());
  browser_begin_shutdown();
  browser_message("WebGL context lost; restart required");
  for(int i=0;i<3;++i) {
    now+=100;
    browser_begin_shutdown();
    browser_next_frame();
    browser_poll();
    browser_status("cleanup");
  }
  assert(first==1 && frames==3 && polls==1 && statuses==1);
  assert(message=="WebGL context lost; restart required");
  browser_pref_written();
  assert(prefs==1);
}
