#include <compat/browser.h>

#include <stdlib.h>

#ifdef FF_BROWSER

#include <emscripten.h>

// The next animation frame. A hidden tab gets none, so a timer stands in (the browser slows it
// down to about once a second there).
EM_ASYNC_JS(void, wait_for_frame, (), {
  await new Promise(resolve => {
    const timer = setTimeout(resolve, 100);
    requestAnimationFrame(() => { clearTimeout(timer); resolve(); });
  });
});

// A short wait: a message to itself, which browsers don't hold back the way they do timers.
EM_ASYNC_JS(void, yield_to_browser, (), {
  await new Promise(resolve => {
    const channel = new MessageChannel();
    channel.port1.onmessage = resolve;
    channel.port2.postMessage(0);
  });
});

EM_JS(void, show_status, (const char *text), {
  if (Module.ffStatus) Module.ffStatus(UTF8ToString(text));
});

EM_JS(void, first_frame, (), {
  if (Module.ffFirstFrame) Module.ffFirstFrame();
});

EM_JS(void, set_message, (const char *text), {
  Module.ffMessage = UTF8ToString(text);
});

// ffPrefWritten is in web/pre.js.
EM_JS(void, pref_written, (const char *path), {
  ffPrefWritten(path ? UTF8ToString(path) : null);
});

EM_JS(int, gl_context_lost, (), {
  return Module.ffGlContextLost ? 1 : 0;
});

EM_JS(int, gl_context_restored, (), {
  return Module.ffGlContextRestored ? 1 : 0;
});

EM_JS(void, gl_acknowledge_restored, (), {
  Module.ffGlContextLost = false;
  Module.ffGlContextRestored = false;
});

EM_JS(unsigned, gl_loss_epoch, (), {
  return Module.ffGlLossEpoch >>> 0;
});

EM_JS(unsigned, gl_restored_epoch, (), {
  return Module.ffGlRestoredEpoch >>> 0;
});

// Single-use per epoch, and refused while a newer loss is unanswered.
EM_JS(int, gl_acknowledge_epoch, (unsigned expected), {
  if ((Module.ffGlLossEpoch >>> 0) !== (expected >>> 0) ||
      (Module.ffGlRestoredEpoch >>> 0) !== (expected >>> 0))
    return 0;
  Module.ffGlContextLost = false;
  Module.ffGlContextRestored = false;
  return 1;
});

BrowserGlEpochs browser_gl_epochs()
{
  return {gl_loss_epoch(), gl_restored_epoch()};
}

bool browser_gl_context_lost()
{
  return gl_context_lost() != 0;
}

bool browser_gl_context_restored()
{
  return gl_context_restored() != 0;
}

void browser_gl_acknowledge_restored()
{
  gl_acknowledge_restored();
}

static double last_wait = 0;  // when the game last let the browser run (ms)
static bool   exiting = false;
static unsigned acknowledged_epoch = 0;

bool browser_gl_acknowledge_restoration(unsigned expected_loss)
{
  if(exiting || !expected_loss || expected_loss==acknowledged_epoch) return false;
  if(!gl_acknowledge_epoch(expected_loss)) return false;
  acknowledged_epoch=expected_loss;
  return true;
}

unsigned browser_gl_wait_for_restoration(unsigned max_wait_ms)
{
  if(exiting || !browser_gl_context_lost()) return 0;
  const double start=emscripten_get_now();
  for(unsigned waits=0;;++waits) {
    if(exiting) return 0;
    const auto e=browser_gl_epochs();
    if(e.loss && e.loss!=acknowledged_epoch && e.restored==e.loss) return e.loss;
    if(waits>=600 || emscripten_get_now()-start>=max_wait_ms) return 0;
    wait_for_frame();
    last_wait=emscripten_get_now();
  }
}

void browser_next_frame()
{
  static bool shown = false;
  if (!shown)
  {
    shown = true;
    first_frame();
  }
  if (exiting)
    return;
  wait_for_frame();
  last_wait = emscripten_get_now();
}

void browser_poll()
{
  if (exiting || emscripten_get_now() - last_wait < 10)
    return;
  yield_to_browser();
  last_wait = emscripten_get_now();
}

void browser_status(const char *text)
{
  show_status(text);
  wait_for_frame();
}

void browser_pref_written(const char *path)
{
  pref_written(path);
}

void browser_message(const char *text)
{
  set_message(text);
}

void browser_exit(int code)
{
  exiting = true;
  exit(code);
}

#else

BrowserGlEpochs browser_gl_epochs()
{
  return {0,0};
}

unsigned browser_gl_wait_for_restoration(unsigned)
{
  return 0;
}

bool browser_gl_acknowledge_restoration(unsigned)
{
  return false;
}

bool browser_gl_context_lost()
{
  return false;
}

bool browser_gl_context_restored()
{
  return false;
}

void browser_gl_acknowledge_restored()
{
}

void browser_next_frame()
{
}

void browser_poll()
{
}

void browser_status(const char *)
{
}

void browser_pref_written(const char *)
{
}

void browser_message(const char *)
{
}

void browser_exit(int code)
{
  exit(code);
}

#endif
