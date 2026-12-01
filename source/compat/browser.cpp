#include <compat/browser.h>

#include <stdlib.h>

#ifdef FF_BROWSER

#include <emscripten.h>
#include <emscripten/html5_webgl.h>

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
EM_JS(void, pref_written, (), {
  ffPrefWritten();
});

EM_JS(int, gl_context_lost, (), {
  return Module.ffGlContextLost ? 1 : 0;
});

EM_JS(unsigned, gl_loss_epoch, (), {
  return Module.ffGlLossEpoch >>> 0;
});

EM_JS(unsigned, gl_restored_epoch, (), {
  return Module.ffGlRestoredEpoch >>> 0;
});

BrowserGlEpochs browser_gl_epochs()
{
  return {gl_loss_epoch(),gl_restored_epoch()};
}

bool browser_gl_restoration_ready(unsigned expected_loss)
{
  const auto epochs=browser_gl_epochs();
  if(!expected_loss || epochs.loss!=expected_loss || epochs.restored!=expected_loss)
    return false;
  const auto handle=emscripten_webgl_get_current_context();
  return handle && !emscripten_is_webgl_context_lost(handle);
}

static bool lost=false;
static unsigned acknowledged_epoch=0;
static bool exiting=false;

// Acknowledgment is explicit, synchronous and single-use per loss epoch.
// It cannot authorize scene presentation; the renderer owns that gate.
EM_JS(int, gl_acknowledge_epoch, (unsigned expected), {
  if ((Module.ffGlLossEpoch >>> 0) !== (expected >>> 0) ||
      (Module.ffGlRestoredEpoch >>> 0) !== (expected >>> 0))
    return 0;
  Module.ffGlContextLost = false;
  return 1;
});

bool browser_gl_acknowledge_restoration(unsigned expected_loss)
{
  if(exiting || expected_loss==acknowledged_epoch ||
     !browser_gl_restoration_ready(expected_loss))
    return false;
  if(!gl_acknowledge_epoch(expected_loss)) return false;
  acknowledged_epoch=expected_loss;
  lost=false;
  return true;
}

bool browser_gl_context_lost()
{
  // A live loss may be visible before the canvas event listener runs.
  // Keep the result sticky even after the SDL context wrapper is retired.
  if(!lost) {
    const auto handle=emscripten_webgl_get_current_context();
    lost=gl_context_lost()!=0 ||
         (handle && emscripten_is_webgl_context_lost(handle));
  }
  return lost;
}

static double last_wait = 0;  // when the game last let the browser run (ms)

// Reuse the existing suspension primitive: no nested animation loop and
// no game work while waiting. Bound both elapsed time and suspension count.
unsigned browser_gl_wait_for_restoration(unsigned max_wait_ms)
{
  if(exiting || !browser_gl_context_lost()) return 0;
  const double start=emscripten_get_now();
  for(unsigned waits=0;;++waits) {
    if(exiting) return 0;
    const auto epochs=browser_gl_epochs();
    if(epochs.loss!=acknowledged_epoch &&
       browser_gl_restoration_ready(epochs.loss)) return epochs.loss;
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
  if (exiting)
    return;
  show_status(text);
  wait_for_frame();
}

void browser_pref_written()
{
  pref_written();
}

void browser_message(const char *text)
{
  set_message(text);
}

void browser_begin_shutdown()
{
  exiting = true;
}

void browser_exit(int code)
{
  browser_begin_shutdown();
  exit(code);
}

#else

unsigned browser_gl_wait_for_restoration(unsigned)
{
  return 0;
}

bool browser_gl_acknowledge_restoration(unsigned)
{
  return false;
}

bool browser_gl_restoration_ready(unsigned)
{
  return false;
}

BrowserGlEpochs browser_gl_epochs()
{
  return {0,0};
}

void browser_begin_shutdown()
{
}

bool browser_gl_context_lost()
{
  return false;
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

void browser_pref_written()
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
