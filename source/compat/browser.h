#pragma once

// The browser build (phase 9, FF_BROWSER): what the game needs from its page (web/index.html,
// web/pre.js). Elsewhere these do nothing.

// After a frame is shown: wait for the browser's next frame, as SDL_RenderPresent with vsync
// does on the desktop. The browser shows the canvas, plays the sound and delivers input only
// while the game waits (JSPI suspends it).
void browser_next_frame();

// From the message pump (Comm::process_messages): lets the browser run when the game hasn't waited
// for a while, so a loop that polls for the other players still gets their messages (the browser
// delivers them only while the game waits). Frames and idle time wait anyway.
void browser_poll();

// A startup stage: the page shows it and repaints.
void browser_status(const char *text);

// Ends the game: exit(code), which runs the static destructors and the quits and tells the page.
// From here on nothing waits for the browser: the game can't be suspended inside exit().
// Disable browser suspension before exceptional engine cleanup begins.
void browser_begin_shutdown();
[[noreturn]] void browser_exit(int code);

// The engine's last error message, which the page shows when the game ends.
void browser_message(const char *text);

// A file in the preferences directory changed. The page copies the directory to IndexedDB, which
// keeps it across visits (shortly afterwards, once for several writes).
void browser_pref_written();

// Sticky WebGL context loss until explicit acknowledgment; false on native/Node builds.
bool browser_gl_context_lost();

// Observed canvas event epochs; zero on native/Node builds. Reading them
// never acknowledges loss or authorizes rendering.
struct BrowserGlEpochs {
  unsigned loss;
  unsigned restored;
};
BrowserGlEpochs browser_gl_epochs();

// Read-only recovery candidate check. The caller must still reconstruct and
// authorize a complete redraw. Never clears sticky loss; false outside browser.
bool browser_gl_restoration_ready(unsigned expected_loss);

// Only after successful resource reconstruction at a safe boundary. Does not
// authorize presentation; the renderer still requires a complete redraw.
// Each loss epoch may be acknowledged once, never during shutdown.
bool browser_gl_acknowledge_restoration(unsigned expected_loss);

// At a safe frame boundary only. Wait for a live restored generation using
// the existing browser suspension primitive. Zero means unavailable/timeout.
// Does not clear sticky loss or authorize rendering.
unsigned browser_gl_wait_for_restoration(unsigned max_wait_ms);
