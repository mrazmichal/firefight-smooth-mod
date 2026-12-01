#include "1sp_native_cpu.h"
#include "1sp_viewport.h"
#include "1sp_hdrs.h"
#include "1sp_vide.h"
#include "1sp_gl.h"
#include "1sp_gpu_backend.h"
#include "1sp_gpu_geometry.h"
#include "1sp_renderer_config.h"
#include <compat/browser.h>
#include <SDL.h>
#include <1ba.h>
#include <1rg.h>

//----- komunikaty -----------------------------------------------------------

static char F_vdnotinit[] = "unable to %s: none video mode mode set";

//----- stale i zmienne ------------------------------------------------------

static Screen last_screen;
int Video_device::active;

//----- none device ----------------------------------------------------------

void    VD_none::init(int x, int y)
{
  (void)x,y;
}

void    VD_none::quit(int changemode)
{
  (void)changemode;
}

void    VD_none::update_palette (Color *palette, char *gamma)
{
  (void)palette,gamma;
}

Screen *VD_none::get_screen (int mode)
{
  (void)mode;
  FAILURE(F_vdnotinit,"get_screen");
  return((Screen*)NULL);
}

void    VD_none::release_screen (void)
{
  FAILURE(F_vdnotinit,"release_screen");
}

void    VD_none::show_screen (HDC hdc)
{
  (void)hdc;
}

void    VD_none::clear_screen (HDC hdc)
{
  (void)hdc;
}

//----- SDL device (port) ----------------------------------------------------

static SDL_Window   *sdl_window;
static SDL_Renderer *sdl_renderer;
static SDL_Texture  *sdl_texture;
static int texture_w=0,texture_h=0;
static RECT          mouse_rect;   // the picture's area in the window, as last given to the mouse
// Mods: fill. Settings [Mods] fill: 1 = the picture fills the window or screen (default), 0 = whole
// multiples only, with black borders (as before). Filling scales the picture up by whole pixels to
// a size over the window's and then smoothly down to it ("sharp bilinear"), so the pixels stay
// sharp and even; only their edges get a one-pixel blend.
static int           fill_screen=-1;
static SDL_Texture  *fill_texture;  // the whole multiple, scaled down to the window
static int           fill_w, fill_h;
// Mods: gl. Settings [Mods] gl: 1 = the palette and the scaling in a shader (default; 1sp_gl.cpp),
// 0 = the SDL renderer, which converts the palette on the CPU. The engine switch gl=<n> overrides it
// for one run. A GL that can't start (context, shaders) falls back to the renderer by itself.
static std::unique_ptr<ff_render::GpuBackend> indexed_backend;
static std::unique_ptr<ff_render::ScopedRenderTarget> indexed_binding;
static ff_render::SurfaceView indexed_root;
static ff_render::SurfaceView native_root;
static std::unique_ptr<ff_render::NativeCommandBackend> native_backend;
// Per-acquired-frame presentation state, never serialized into game input.
static ff_render::NativeCpuSession native_cpu_session;
static bool native_frame_submitted=false;
static int native_frame_zoom=100;
static bool native_world_aim=false;
void Video::native_world_input(bool aiming) noexcept { native_world_aim=aiming; }
static RendererConfig::Backend resolve_backend()
{
  // Copy CLI value before another Cmd_line call overwrites its shared buffer.
  const char* cli=Cmd_line::get_string("renderer",NULL);
  const bool explicit_mode=cli!=NULL;
  const std::string requested=cli?cli:"";
  const bool parity=Cmd_line::get_int("gpu_indexed",0)!=0;
  const bool native=Cmd_line::get_int("gpu_native",0)!=0;
  const char* saved=Registry::get_string("Mods","renderer","cpu");
  const auto backend=RendererConfig::resolve(saved,explicit_mode?requested.c_str():NULL,parity,native,Video::headless||Comm::headless);
  if(backend==RendererConfig::Backend::invalid)
    throw std::logic_error("invalid or conflicting renderer configuration");
  return backend;
}
// Renderer selection is startup configuration, not a per-draw registry lookup.
static RendererConfig::Backend selected_backend()
{
  static const auto backend=resolve_backend();
  return backend;
}
static bool native_cpu_enabled() {
  static const auto mode=[] {
    // Resolve the backend first because command-line lookups share a return buffer.
    const auto backend=selected_backend();
    return RendererConfig::native_cpu_option(Cmd_line::get_string("native_cpu",NULL),backend,Video::headless||Comm::headless);
  }();
  if(mode==RendererConfig::NativeCpu::invalid)
    throw std::logic_error("native_cpu must be 0 or 1; native_cpu=1 requires CPU renderer and a graphical session");
  return mode==RendererConfig::NativeCpu::enabled;
}
void vd_validate_native_cpu_config() { (void)native_cpu_enabled(); }
static bool native_indexed() { return selected_backend()==RendererConfig::Backend::native; }
static bool strict_indexed (void)
{
  return selected_backend()!=RendererConfig::Backend::cpu;
}
static int           gl_on;          // the window has a GL context and the shader
static int           window_wanted;  // create_window was called (not headless); opened on first use
static char          window_title[256];
static bool gameplay_redraw=false;
static bool context_redraw_pending=false;
static VdGlFrameTransfers context_transfer_baseline;
static bool same_frame_transfers(const VdGlFrameTransfers& a,const VdGlFrameTransfers& b)
{
  return a.legacy_uploads==b.legacy_uploads && a.scene_seeds==b.scene_seeds &&
         a.scene_readbacks==b.scene_readbacks && a.uploaded_pixels==b.uploaded_pixels &&
         a.readback_pixels==b.readback_pixels;
}
// A browser can lose WebGL while C++ is suspended in frame/event pacing.
// Fail explicitly rather than use stale handles or silently upload CPU bytes.
// Partial-screen paths still fail closed; only a full gameplay redraw may recover.
// The WebGL loss event is asynchronous. The actual context can already
// be lost before the sticky JS notification has been delivered.
static bool gl_loss_pending()
{
#ifdef __EMSCRIPTEN__
  return gl_on && (browser_gl_context_lost() || vd_gl_context_lost());
#else
  return false;
#endif
}
static void check_browser_gl_loss(const char* boundary)
{
  if(!gl_loss_pending()) return;
  MESSAGE("WebGL loss outside recovery boundary: %s", (char*)boundary);
  vd_gl_quit_lost();
  indexed_binding.reset();
  native_backend.reset();
  indexed_backend.reset();
  if(native_root.storage && indexed_root.storage)
    indexed_root.storage->invalidateGpu();
  gl_on=0;
  throw std::logic_error("WebGL context lost; restart required");
}

static void open_window (void);
static void output_size (int *w, int *h);
static void layout(int width,int height,int out_w,int out_h,SDL_Rect* dst,int* sharp);

// The 20 colours Windows reserved in an 8-bit palette. The DirectDraw device kept them at
// indices 0-9 and 246-255 (GetSystemPaletteEntries), so those indices always showed these
// colours whatever the game palette said.
static const unsigned char static_colors[20][3] = {
  {  0,  0,  0}, {128,  0,  0}, {  0,128,  0}, {128,128,  0}, {  0,  0,128},
  {128,  0,128}, {  0,128,128}, {192,192,192}, {192,220,192}, {166,202,240},
  {255,251,240}, {160,160,164}, {128,128,128}, {255,  0,  0}, {  0,255,  0},
  {255,255,  0}, {  0,  0,255}, {255,  0,255}, {  0,255,255}, {255,255,255}};

static unsigned argb (int r, int g, int b)
{
  return 0xff000000u|((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
}

static SDL_DisplayMode desktop_mode;  // mods

int vd_sdl_auto_wide_sx (void)
{
  if((desktop_mode.w<=0)||(desktop_mode.h<=0))
    return 320;
  // 200 half-res rows shown at the desktop's aspect (a 4:3 stretch makes rows 1.2 times taller).
  double rows=Video::stretch_43 ?240.0 :200.0;
  return (int)(rows*desktop_mode.w/desktop_mode.h+0.5);
}

int vd_sdl_fill (void)
{
  if(fill_screen<0)
  {
    fill_screen=(int)Registry::get_int("Mods","fill",1);  // mods: fill
    Registry::set_int("Mods","fill",(unsigned)fill_screen);
    fill_screen=(int)Cmd_line::get_int("fill",fill_screen);  // this run only, not saved
  }
  return fill_screen;
}

// Mods: scale. The whole multiple of the picture that fits the window or the screen: so many
// pixels of the framebuffer for each pixel of the 640x400 picture. At most 3 (2 in a browser);
// without fill only a factor of the multiple, so the picture still shows at a whole multiple.
int vd_sdl_auto_scale (void)
{
  open_window();
  if(!sdl_window||(!sdl_renderer&&!gl_on))
    return 1;
  int pw=screen_sx*2, ph=Video::stretch_43 ?480 :400;
  int w=0,h=0;
  output_size(&w,&h);
  if(Video::fullscreen&&(desktop_mode.w>0))
  {
    // The window may not have gone full screen yet; the desktop in the renderer's pixels.
    int ww,wh;
    SDL_GetWindowSize(sdl_window,&ww,&wh);
    double dpi=(ww>0) ?(double)w/ww :1.0;
    w=(int)(desktop_mode.w*dpi);
    h=(int)(desktop_mode.h*dpi);
  }
  int f=SDL_min(w/pw,h/ph);
#ifdef __EMSCRIPTEN__
  int kmax=2;
#else
  int kmax=3;
#endif
  if(f<1)
    return 1;
  int k=SDL_min(f,kmax);
  if(!vd_sdl_fill())
    while((k>1)&&(f%k!=0))
      k--;
  return k;
}

void vd_sdl_fit_window (void)
{
  open_window();
#ifdef __EMSCRIPTEN__
  return;  // the page sizes the canvas
#endif
  if(!sdl_window)
    return;
  // open_window has validated the explicit native test dimensions.
  // Preserve the requested window aspect so layout exercises letterboxing,
  // instead of resizing the test window to the picture's aspect.
  if(Cmd_line::get_int("gpu_test_window_w",0) ||
     Cmd_line::get_int("gpu_test_window_h",0))
    return;
  if(Video::fullscreen)  // mods: [Mods] fullscreen, set after the window was made
  {
    if(!(SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_FULLSCREEN_DESKTOP))
      SDL_SetWindowFullscreen(sdl_window,SDL_WINDOW_FULLSCREEN_DESKTOP);
    return;
  }
  int w,h;
  SDL_GetWindowSize(sdl_window,&w,&h);
  int base_h=Video::stretch_43 ?480 :400;
  int nw=(int)((long long)screen_sx*2*h/base_h);
  if(nw!=w)
  {
    SDL_SetWindowSize(sdl_window,nw,h);
    SDL_SetWindowPosition(sdl_window,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED);
  }
}

// Port: the window opens on first use (open_window), when the settings ([Mods] gl, fullscreen,
// widescreen) are known: the registry starts after create_window.
void    VD_sdl::create_window (const char *title)
{
  if(SDL_InitSubSystem(SDL_INIT_VIDEO)!=0)
    FAILURE2(Spr_error::ddraw_failure,"cannot initialize SDL video: %s",(char*)SDL_GetError());
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"nearest");
  if(SDL_GetDesktopDisplayMode(0,&desktop_mode)!=0)  // mods: was a local desktop
    memset(&desktop_mode,0,sizeof(desktop_mode));
  SDL_strlcpy(window_title,title ?title :"",sizeof(window_title));
  window_wanted=1;
  // Windows activated a new window (WM_ACTIVATEAPP); until then nothing is shown.
  Video_device::active=1;
}

static void open_window (void)
{
  if(sdl_window||!window_wanted)
    return;
  if(browser_gl_context_lost())
    throw std::logic_error("WebGL context lost; restart required");
  // Twice the game resolution, or the largest whole multiple that fits on the desktop.
  int base_w=screen_sx*2, base_h=Video::stretch_43 ?480 :400;  // mods: was 640
  int scale=2;
  if(desktop_mode.w>0)
    while((scale>1)&&((base_w*scale>desktop_mode.w*9/10)||(base_h*scale>desktop_mode.h*9/10)))
      scale--;
  int window_w=base_w*scale,window_h=base_h*scale;
  // Explicit test-only window size. Do not persist it or change simulation geometry.
  const int test_w=Cmd_line::get_int("gpu_test_window_w",0);
  const int test_h=Cmd_line::get_int("gpu_test_window_h",0);
  if(test_w||test_h) {
    if((!native_indexed() && !Cmd_line::get_int("frame_trace",0)) ||
       Video::fullscreen||test_w<=0||test_h<=0)
      throw std::logic_error("test window requires native GPU or frame trace, positive dimensions and windowed mode");
    window_w=test_w; window_h=test_h;
  }
  Uint32 flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI;
  if(Video::fullscreen)
    flags|=SDL_WINDOW_FULLSCREEN_DESKTOP;
  // Mods: gl (see gl_on).
  int want_gl=(int)Registry::get_int("Mods","gl",1);
  Registry::set_int("Mods","gl",(unsigned)(want_gl!=0));
  want_gl=(int)Cmd_line::get_int("gl",want_gl);  // this run only, not saved
  if(strict_indexed()&&!want_gl)
    throw std::logic_error("strict indexed renderer requires gl=1");
  if(want_gl)
  {
    vd_gl_attributes();
    sdl_window=SDL_CreateWindow(window_title,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
      window_w,window_h,flags|SDL_WINDOW_OPENGL);
    const char *error=SDL_GetError();
    if(sdl_window&&vd_gl_init(sdl_window,&error))
    {
#ifndef __EMSCRIPTEN__
#ifdef NDEBUG
      vd_gl_set_checks(Cmd_line::get_int("gl_check",0)!=0);
#else
      vd_gl_set_checks(Cmd_line::get_int("gl_check",1)!=0);
#endif
#endif
      gl_on=1;
      SYSINFO("video: OpenGL %s, %s", (char*)vd_gl_info(), Video::fullscreen ?"full screen" :"window");
    }
    else
    {
      if(!strict_indexed())
        SYSINFO("video: OpenGL not available (%s), using the SDL renderer", (char*)error);
      if(sdl_window)
        SDL_DestroyWindow(sdl_window);
      sdl_window=NULL;
      SDL_GL_ResetAttributes();
      if(strict_indexed())
        throw std::logic_error("strict indexed renderer could not initialize GL");
    }
  }
  if(!gl_on)
  {
    sdl_window=SDL_CreateWindow(window_title,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
      base_w*scale,base_h*scale,flags);
    if(!sdl_window)
      FAILURE2(Spr_error::ddraw_failure,"cannot create window: %s",(char*)SDL_GetError());
    sdl_renderer=SDL_CreateRenderer(sdl_window,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    if(!sdl_renderer)
      sdl_renderer=SDL_CreateRenderer(sdl_window,-1,0);
    if(!sdl_renderer)
      FAILURE2(Spr_error::ddraw_failure,"cannot create renderer: %s",(char*)SDL_GetError());
    SDL_RendererInfo info;
    if(SDL_GetRendererInfo(sdl_renderer,&info)==0)
      SYSINFO("video: SDL renderer %s, %s", (char*)info.name, Video::fullscreen ?"full screen" :"window");
  }
}

// The drawable's size in pixels (high-DPI displays have more than the window).
static void output_size (int *w, int *h)
{
  *w=*h=0;
  if(gl_on)
    vd_gl_drawable_size(sdl_window,w,h);
  else if(sdl_renderer)
    SDL_GetRendererOutputSize(sdl_renderer,w,h);
}

// Test-only, opt-in HiDPI lifecycle probe. The dedicated Weston test backend
// creates a 2x Wayland output so the same SDL window has distinct logical and
// drawable dimensions. Keep platform operations on the render/event thread.
static int hidpi_lifecycle_stage=0;
static Uint32 hidpi_lifecycle_wait_started=0;
static bool hidpi_lifecycle_test(void)
{
  return Cmd_line::get_int("hidpi_lifecycle_test",0)==1 &&
    native_indexed() && sdl_window!=NULL;
}
static void hidpi_lifecycle_trace(const char *stage)
{
  int win_w=0,win_h=0,draw_w=0,draw_h=0;
  SDL_GetWindowSize(sdl_window,&win_w,&win_h);
  output_size(&draw_w,&draw_h);
  const auto stats=vd_gl_frame_transfers();
  MESSAGE("HIDPITRACE stage=%s window=%dx%d drawable=%dx%d target=%dx%d generation=%llu legacy=%llu seed=%llu readback=%llu uploaded=%llu readpixels=%llu",
    stage,win_w,win_h,draw_w,draw_h,native_root.rect.w,native_root.rect.h,
    (unsigned long long)vd_gl_scene_generation(),
    (unsigned long long)stats.legacy_uploads,(unsigned long long)stats.scene_seeds,
    (unsigned long long)stats.scene_readbacks,(unsigned long long)stats.uploaded_pixels,
    (unsigned long long)stats.readback_pixels);
}
static void hidpi_lifecycle_after_present(void)
{
  if(!hidpi_lifecycle_test()) return;
  int win_w=0,win_h=0;
  SDL_GetWindowSize(sdl_window,&win_w,&win_h);
  switch(hidpi_lifecycle_stage)
  {
    case 0:
      hidpi_lifecycle_trace("initial");
      if(SDL_SetWindowFullscreen(sdl_window,SDL_WINDOW_FULLSCREEN_DESKTOP)!=0)
        throw std::logic_error("HiDPI probe could not enter fullscreen");
      hidpi_lifecycle_stage=1;
      break;
    case 1:
      if(!(SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_FULLSCREEN_DESKTOP)) return;
      hidpi_lifecycle_trace("fullscreen");
      if(SDL_SetWindowFullscreen(sdl_window,0)!=0)
        throw std::logic_error("HiDPI probe could not leave fullscreen");
      hidpi_lifecycle_stage=2;
      break;
    case 2:
      if(SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_FULLSCREEN_DESKTOP) return;
      SDL_SetWindowSize(sdl_window,480,300);
      hidpi_lifecycle_stage=3;
      break;
    case 3:
      if(win_w!=480||win_h!=300) return;
      hidpi_lifecycle_trace("resized");
      hidpi_lifecycle_stage=4;
      hidpi_lifecycle_wait_started=SDL_GetTicks();
      SDL_MinimizeWindow(sdl_window);
      break;
    case 4:
      if(SDL_TICKS_PASSED(SDL_GetTicks(),hidpi_lifecycle_wait_started+5000))
        throw std::runtime_error("HiDPI probe: compositor did not acknowledge minimize within 5 seconds");
      break;
    case 5:
      if(SDL_TICKS_PASSED(SDL_GetTicks(),hidpi_lifecycle_wait_started+5000))
        throw std::runtime_error("HiDPI probe: compositor did not acknowledge restore within 5 seconds");
      break;
    case 6:
      if((SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_MINIMIZED)||win_w!=480||win_h!=300) return;
      hidpi_lifecycle_trace("restored");
      SDL_SetWindowSize(sdl_window,400,300);
      hidpi_lifecycle_stage=7;
      break;
    case 7:
      if(win_w!=400||win_h!=300) return;
      hidpi_lifecycle_trace("letterboxed");
      MESSAGE("HIDPITRACE stage=complete");
      hidpi_lifecycle_stage=8;
      break;
    default:
      break;
  }
}
void vd_sdl_hidpi_lifecycle_event(int event)
{
  if(!hidpi_lifecycle_test()) return;
  if(hidpi_lifecycle_stage==4 && event==SDL_WINDOWEVENT_MINIMIZED)
  {
    hidpi_lifecycle_trace("minimized");
    hidpi_lifecycle_stage=5;
    hidpi_lifecycle_wait_started=SDL_GetTicks();
    SDL_RestoreWindow(sdl_window);
  }
  else if(hidpi_lifecycle_stage==5 && event==SDL_WINDOWEVENT_RESTORED)
    hidpi_lifecycle_stage=6;
}

// Rebuild only at screen acquisition, never while presenting a completed
// command stream. Minimized windows keep the last valid target.
static bool refresh_native_target(int picture_w,int picture_h)
{
  int dw,dh,sharp;
  SDL_Rect dst;
  output_size(&dw,&dh);
  if(dw<=0||dh<=0) return false;
  const int test_w=Cmd_line::get_int("gpu_test_window_w",0);
  const int test_h=Cmd_line::get_int("gpu_test_window_h",0);
  if((test_w||test_h)&&(dw!=test_w||dh!=test_h))
    throw std::logic_error("native test drawable dimensions differ from request");
  layout(picture_w,picture_h,dw,dh,&dst,&sharp);
  ff_gpu::RenderViewport viewport{};
  if(!ff_gpu::viewport_from_world(dw,dh,dst.x,dst.y,dst.w,dst.h,
                                  screen_sx,screen_sy,viewport)) return false;
  if(native_root.storage && native_root.rect.w==dst.w && native_root.rect.h==dst.h)
    return true;
  // Preserve the logical token and its views; retire the physical generation
  // before allocating the replacement. No seed/readback on resize.
  indexed_binding.reset();
  native_backend.reset();
  const auto retired=native_root;
  const auto generation=vd_gl_scene_generation();
  const auto transfers=vd_gl_frame_transfers();
  indexed_backend->end();
  native_root=ff_render::SurfaceView();
  native_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
    dst.w,dst.h,dst.w,ff_render::Role::visual));
  indexed_backend->begin(native_root,0);
  if(retired.storage && (retired.storage->authority()!=ff_render::Authority::invalid ||
       retired.generation==retired.storage->generation() || vd_gl_scene_generation()==generation ||
       !same_frame_transfers(transfers,vd_gl_frame_transfers())))
    throw std::logic_error("native resize failed generation or transfer contract");
  indexed_root.storage->gpuWritten();
  native_backend=std::make_unique<ff_render::NativeCommandBackend>(
    indexed_root,native_root,*indexed_backend,viewport);
  indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(
    indexed_root,native_root,*native_backend);
  return true;
}

// Only Game::render_frame calls this, before acquiring the screen. Do not
// recover in arbitrary UI/partial-screen drawing or resume a lost command stream.
void vd_sdl_begin_gameplay_redraw()
{
  if(gl_loss_pending() && !strict_indexed() && native_cpu_enabled()) {
    native_cpu_session.invalidateCompleted();
    const unsigned loss_epoch=browser_gl_wait_for_restoration(10000u);
    if(!loss_epoch || vd_gl_context_lost())
      throw std::logic_error("WebGL CPU context restoration timed out");
    if(!vd_gl_restore_presentation())
      throw std::logic_error("cannot restore CPU presentation resources");
    texture_w=texture_h=0;
    if(!browser_gl_acknowledge_restoration(loss_epoch))
      throw std::logic_error("WebGL context lost again during recovery");
    MESSAGE("WebGL native CPU presentation restored");
  }
  if(gl_loss_pending() && native_indexed()) {
    MESSAGE("CONTEXTTRACE lost");
    const unsigned loss_epoch=browser_gl_wait_for_restoration(10000u);
    if(!loss_epoch || vd_gl_context_lost())
      throw std::logic_error("WebGL context restoration timed out");
    const int picture_w=indexed_root.rect.w,picture_h=indexed_root.rect.h;
    const auto old_generation=vd_gl_scene_generation();
    const auto transfers=vd_gl_frame_transfers();
    // Abandon old GL names first: ending the old backend must not touch the
    // restored context. The new scene is blank until the full redraw below.
    indexed_binding.reset();
    native_backend.reset();
    MESSAGE("WebGL recovery: rebuilding presentation resources");
    if(!vd_gl_restore_presentation()) {
      MESSAGE("WebGL recovery: presentation rebuild failed: %s", (char*)vd_gl_scene_error());
      throw std::logic_error("cannot restore WebGL presentation resources");
    }
    indexed_backend.reset();
    indexed_root.storage->invalidateGpu();
    native_root=ff_render::SurfaceView();
    indexed_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
      picture_w,picture_h,picture_w,ff_render::Role::visual));
    indexed_backend=std::make_unique<ff_render::GpuBackend>(
      Cmd_line::get_int("gpu_atlas",0)!=0,Cmd_line::get_int("gpu_batch",0)!=0);
    MESSAGE("WebGL recovery: rebuilding indexed drawable");
    if(!refresh_native_target(picture_w,picture_h) ||
       vd_gl_scene_generation()==old_generation)
      throw std::logic_error("cannot rebuild native GPU scene after WebGL loss");
    const auto after=vd_gl_frame_transfers();
    if(!same_frame_transfers(after,transfers))
      throw std::logic_error("unexpected framebuffer transfer during WebGL recovery");
    if(!browser_gl_acknowledge_restoration(loss_epoch))
      throw std::logic_error("WebGL context lost again during recovery");
    context_transfer_baseline=transfers;
    context_redraw_pending=true;
    MESSAGE("CONTEXTTRACE restored");
  }
  gameplay_redraw=true;
}

void vd_sdl_end_gameplay_redraw() noexcept
{
  gameplay_redraw=false;
  native_world_aim=false;
  native_frame_zoom=100;
}

// World coordinates remain relative to the stock camera. The expanded
// Screen adds exact half-margins in hires pixels (including odd world extents).
// A temporary GPU token has no backing CPU pixels or extra GL scene.
bool Video::draw_expanded_world(Screen& stock,void (*draw)(Screen&,int,int,void*),void* context)
{
  if(draw && &stock==&last_screen && ff_render::ScopedRenderTarget::nativeCpuOwns(stock.render_view())) {
    const auto z=ff_render::zoom_extent(stock.sx,stock.sy,int(Cmd_line::get_int("zoom",100)));
    if(!z.valid() || z.percent==100 || !native_cpu_session.beginWorld(stock.render_view(),z.percent)) return false;
    struct EndWorld { ~EndWorld() { native_cpu_session.endWorld(); } } end;
    draw(stock,z.gatherExtraX(),z.gatherExtraY(),context);
    native_frame_zoom=z.percent;
    return true;
  }
  // Experimental explicit opt-in via zoom; stock remains the default.
#ifdef FF_GPU_ZOOM_REPLAY_TEST
  const bool test_zoom=Cmd_line::get_int("gpu_zoom_replay_test",0)==1;
#endif
  if(!draw || !native_backend || &stock!=&last_screen ||
     stock.type!=Spr::hires || !ff_render::ScopedRenderTarget::nativeOwns(stock.render_view()))
    return false;
  const auto z=ff_render::zoom_extent(stock.sx,stock.sy,int(Cmd_line::get_int("zoom",100)));
  if(!z.valid()||z.percent==100) return false;
  const auto picture=ff_render::zoom_picture(z,stock.real_sx,stock.real_sy);
  if(!picture.valid()) throw std::logic_error("invalid expanded world picture");
  const int w=picture.width,h=picture.height;
  auto storage=std::make_shared<ff_render::SurfaceStorage>(w,h,w,ff_render::Role::visual);
  storage->gpuWritten();
  const ff_render::SurfaceView token(storage);
  Screen expanded;
  expanded.init_visual(token,z.width,z.height,stock.type);
  expanded.base_ox=stock.base_ox;
  expanded.visual_offset_x=picture.margin_x;
  expanded.visual_offset_y=picture.margin_y;
  expanded.debug_origins=stock.debug_origins;
  expanded.origin(stock.ox,stock.oy);
  {
    ff_render::NativeCommandBackend::ExpandedWorldScope scope(*native_backend,token,z.percent);
    draw(expanded,z.gatherExtraX(),z.gatherExtraY(),context);
  }
  native_frame_zoom=z.percent;
#ifdef FF_GPU_ZOOM_REPLAY_TEST
  if(test_zoom) {
    static int reported_percent=0;
    if(reported_percent!=z.percent) {
      MESSAGE("GPU zoom replay active percent=%d extent=%dx%d",z.percent,z.width,z.height);
      reported_percent=z.percent;
    }
  }
#endif
  return true;
}

// Called only after a successful expanded world pass. Keep the original
// stock Screen and HUD coordinates; project once, not via a resized surface.
void Video::draw_zoom_hud(Screen& stock,void (*draw)(Screen&))
{
  if(draw && &stock==&last_screen && ff_render::ScopedRenderTarget::nativeCpuOwns(stock.render_view())) {
    if(!native_cpu_session.beginWorld(stock.render_view(),native_frame_zoom)) throw std::logic_error("native CPU HUD projection unavailable");
    struct EndHud { Screen& screen; int x,y; ~EndHud() { native_cpu_session.endWorld(); screen.clear_fine(); screen.origin(x,y); } } end{stock,stock.ox,stock.oy};
    stock.clear_fine();
    stock.origin(0,0);
    draw(stock);
    return;
  }
  if(!native_backend || &stock!=&last_screen || !draw ||
     !ff_render::ScopedRenderTarget::nativeOwns(stock.render_view()))
    throw std::logic_error("native HUD requires stock root");
  // Keep the stock world origin for subsequent legacy overlay callers.
  // The HUD itself must not inherit camera residuals or position.
  struct RestoreHudOrigin {
    Screen& screen;
    int x,y;
    ~RestoreHudOrigin() { screen.clear_fine(); screen.origin(x,y); }
  } restore{stock,stock.ox,stock.oy};
  stock.clear_fine();
  stock.origin(0,0);
  ff_render::NativeCommandBackend::ProjectionScope scope(
    *native_backend,ff_render::NativeProjectionScope::hud,native_frame_zoom);
  draw(stock);
}

void    VD_sdl::init(int x, int y)
{
  width=x;
  height=y;
  memset(&mouse_rect,0,sizeof(mouse_rect));  // Video::get_screen gave the framebuffer area
  open_window();
  if(Cmd_line::get_int("gpu_batch",0)&&!Cmd_line::get_int("gpu_atlas",0))
    throw std::logic_error("gpu_batch requires gpu_atlas=1");
  if(Cmd_line::get_int("gpu_atlas",0)&&!strict_indexed())
    throw std::logic_error("gpu_atlas requires strict indexed GPU renderer");
  if(strict_indexed()&&(!gl_on||Video::headless))
    throw std::logic_error("strict indexed renderer requires a GL drawable");
  if(strict_indexed()) {
    if(Video::mode_flag!=Spr::hires)
      throw std::logic_error("strict indexed renderer requires hires GL");
    indexed_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
      width,height,width,ff_render::Role::visual));
    const bool atlas=Cmd_line::get_int("gpu_atlas",0)!=0;
    const bool batch=Cmd_line::get_int("gpu_batch",0)!=0;
    indexed_backend=std::make_unique<ff_render::GpuBackend>(atlas,batch);
    if(batch) MESSAGE("experimental GPU sprite batching active");
    if(atlas) MESSAGE("experimental GPU sprite atlas active");
    if(native_indexed()) {
      if(!refresh_native_target(width,height))
        throw std::logic_error("native indexed renderer requires positive drawable");
      MESSAGE("experimental native indexed GPU scene active");
    } else {
      indexed_backend->begin(indexed_root,0);
      indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(
        indexed_root,*indexed_backend);
    }
    last_screen.init_visual(indexed_root,screen_sx,screen_sy,Video::mode_flag);
    MESSAGE("strict indexed GPU scene active");
  } else {
    screen_buf=(unsigned char*)Heap::alloc(x*y,"main screen");
  }
  if(!strict_indexed()&&gl_on&&!vd_gl_texture(x,y))
    FAILURE2(Spr_error::ddraw_failure,"cannot create the %dx%d GL texture",x,y);
  if(sdl_renderer)
  {
    sdl_texture=SDL_CreateTexture(sdl_renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,x,y);
    if(!sdl_texture)
      FAILURE2(Spr_error::ddraw_failure,"cannot create texture: %s",(char*)SDL_GetError());
  }
  if(!strict_indexed()) { texture_w=x; texture_h=y; }
  for (int i=0; i<256; i++)
    argb[i]=::argb(0,0,0);
}

void    VD_sdl::quit(int changemode)
{
  native_cpu_session.reset();
  texture_w=texture_h=0;
  context_redraw_pending=false;
  // Exit/mode changes can follow a lost-context event without another
  // render boundary. Never issue deletes against that context.
  const bool lost=gl_loss_pending();
  if(lost) vd_gl_quit_lost();
  indexed_binding.reset();
  native_backend.reset();
  indexed_backend.reset();
  if(native_root.storage) {
    indexed_root.storage->invalidateGpu();
    native_root=ff_render::SurfaceView();
  }
  if(gl_on && Cmd_line::get_int("gpu_perf_stats",0)) {
      const auto p=vd_gl_performance();
      char report[512];
      snprintf(report,sizeof(report),
        "GPU performance: scene_draws=%llu present_draws=%llu batch_draws=%llu batch_instances=%llu atlas_hits=%llu atlas_misses=%llu atlas_uploads=%llu atlas_bytes=%llu sprite_uploads=%llu sprite_bytes=%llu scratch_copies=%llu scratch_bytes=%llu atlas_resident=%llu atlas_peak=%llu",
        (unsigned long long)p.scene_draws,(unsigned long long)p.present_draws,
        (unsigned long long)p.batch_draws,(unsigned long long)p.batch_instances,
        (unsigned long long)p.atlas_hits,(unsigned long long)p.atlas_misses,
        (unsigned long long)p.atlas_uploads,(unsigned long long)p.atlas_bytes,
        (unsigned long long)p.sprite_uploads,(unsigned long long)p.sprite_bytes,
        (unsigned long long)p.scratch_copies,(unsigned long long)p.scratch_bytes,
        (unsigned long long)p.atlas_resident,(unsigned long long)p.atlas_peak);
      MESSAGE("%s",report);
  }
  if(indexed_root.storage) {
    if(Cmd_line::get_int("gpu_transfer_stats",0)) {
      const auto stats=vd_gl_frame_transfers();
      char report[256];
      snprintf(report,sizeof(report),
        "GPU frame transfers: legacy=%llu seed=%llu readback=%llu uploaded=%llu readpixels=%llu",
        static_cast<unsigned long long>(stats.legacy_uploads),
        static_cast<unsigned long long>(stats.scene_seeds),
        static_cast<unsigned long long>(stats.scene_readbacks),
        static_cast<unsigned long long>(stats.uploaded_pixels),
        static_cast<unsigned long long>(stats.readback_pixels));
      MESSAGE("%s",report);
    }
    // End the owning pass before destroying its scene and mode-local caches.
    // Even a same-size replacement mode must acquire a fresh scene generation.
    if(gl_on) vd_gl_scene_free();
    indexed_root=ff_render::SurfaceView();
  }
  if(screen_buf)
  {
    last_screen.invalidate_storage();
    Heap::free(screen_buf);
    screen_buf=NULL;
  }
  if(sdl_texture)
  {
    SDL_DestroyTexture(sdl_texture);
    sdl_texture=NULL;
  }
  if(fill_texture)  // mods: fill
  {
    SDL_DestroyTexture(fill_texture);
    fill_texture=NULL;
  }
  if(gl_on)  // mods: gl
    vd_gl_free_texture();
  if(lost) {
    // A mode change cannot retain a dead GL window/context. Force the normal
    // window destruction path; the sticky browser loss flag remains set.
    gl_on=0;
    changemode=0;
  }
  if(!changemode)
  {
    if(gl_on)
    {
      vd_gl_quit();
      gl_on=0;
    }
    if(sdl_renderer)
    {
      SDL_DestroyRenderer(sdl_renderer);
      sdl_renderer=NULL;
    }
    if(sdl_window)
    {
      SDL_DestroyWindow(sdl_window);
      sdl_window=NULL;
    }
    if(window_wanted)
    {
      window_wanted=0;
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
  }
}

// The palette holds 6-bit components; like the original, the output is component*4 (0..252).
void    VD_sdl::update_palette (Color *palette, char *gamma)
{
  for (int i=0; i<256; i++)
  {
    if((i>=10)&&(i<246))
    {
      Color &c=palette[i];
      argb[i]=::argb(gamma[c.rval()]*4,gamma[c.gval()]*4,gamma[c.bval()]*4);
    }
    else
    {
      const unsigned char *c=static_colors[(i<10) ?i :i-236];
      argb[i]=::argb(c[0],c[1],c[2]);
    }
  }
}

Screen *VD_sdl::get_screen (int mode)
{
  native_frame_zoom=100;
  native_world_aim=false;
  check_browser_gl_loss("get_screen");
  // Explicit strict integration path, not the default GL CPU presentation.
  // Headless/Node keep their CPU-only device.
  if(strict_indexed()) {
    if(!gl_on || mode!=Spr::hires || Video::headless)
      throw std::logic_error("strict indexed renderer requires hires GL");
    if(native_indexed()) refresh_native_target(width,height);
    if(!indexed_binding)
      throw std::logic_error("strict indexed renderer has no scene");
    last_screen.init_visual(indexed_root,screen_sx,screen_sy,mode);
  } else last_screen.init(screen_buf,screen_sx,screen_sy,screen_sx,mode);
  if(Video::wide_extra)
  {
    // Mods: widescreen. Everything is drawn shifted by wide_extra (the stock layout centred); the
    // world fills the side strips itself. Clear them for screens that don't (title, menus).
    int e=Screen::convert(Video::wide_extra,mode), w=Screen::convert(screen_sx,mode);
    if(indexed_binding) {
      ff_render::Command strip(ff_render::Operation::rectangle,last_screen.render_view());
      strip.area={0,0,e,height}; ff_render::executeScreenCommand(strip);
      strip.area={w-e,0,e,height}; ff_render::executeScreenCommand(strip);
    } else {
      for (int y=0; y<height; y++)
      {
        memset(screen_buf+y*w,0,e);
        memset(screen_buf+y*w+w-e,0,e);
      }
    }
    last_screen.base_ox=Video::wide_extra;
    last_screen.origin(0,0);
  }
  return(&last_screen);
}

void    VD_sdl::release_screen (void)
{
}

// Letterboxed: the largest whole-number scale that fits, or a fractional one when the window is
// smaller than the picture. Square pixels by default; Video::stretch_43 shows 640x400 at 4:3.
// Mods: fill. *sharp is the whole multiple the picture is scaled up to before it is scaled down
// to dst (see fill_screen), 0 for a plain nearest copy.
static void layout (int width, int height, int out_w, int out_h, SDL_Rect *dst, int *sharp)
{
  const auto view=ff_render::picture_viewport(width,height,out_w,out_h,
    Video::stretch_43!=0,vd_sdl_fill()!=0);
  *dst={view.x,view.y,view.w,view.h};
  *sharp=view.sharp;
}

static unsigned long presentation_submission_serial=0;
static const char* presentation_submission_backend="unknown";
const char* vd_sdl_presentation_submission_backend(void)
{
  return presentation_submission_backend;
}
unsigned long vd_sdl_presentation_submission_serial(void)
{
  return presentation_submission_serial;
}

static void ensure_picture_texture(int w,int h)
{
  if(texture_w==w && texture_h==h && (gl_on || sdl_texture))
    return;
  if(gl_on) {
    texture_w=texture_h=0;
    if(!vd_gl_texture(w,h))
      throw std::logic_error("cannot resize indexed presentation texture");
  } else {
    SDL_Texture* replacement=SDL_CreateTexture(sdl_renderer,SDL_PIXELFORMAT_ARGB8888,
                                                SDL_TEXTUREACCESS_STREAMING,w,h);
    if(!replacement)
      throw std::logic_error("cannot resize SDL presentation texture");
    SDL_SetTextureScaleMode(replacement,SDL_ScaleModeNearest);
    if(sdl_texture) SDL_DestroyTexture(sdl_texture);
    sdl_texture=replacement;
  }
  texture_w=w; texture_h=h;
}

bool Video::begin_native_frame(Screen& picture,int clear_index)
{
  native_frame_submitted=false;
  const bool native_cpu_requested=native_cpu_enabled();
  if(native_cpu_requested && (mode_flag!=Spr::hires || !sdl_window || (!gl_on && !sdl_renderer)))
    throw std::logic_error("native CPU mission requires a hires graphical drawable");
  if(!native_cpu_requested) {
    // A rejected acquisition hands rendering back to the legacy picture.
    // Its next presentation may fail or be skipped entirely.
    native_cpu_session.invalidateCompleted();
    return false;
  }
  if(&picture!=&last_screen)
    throw std::logic_error("native mission requires video picture root");
  int out_w,out_h,sharp;
  SDL_Rect dst;
  output_size(&out_w,&out_h);
  const auto& root=picture.render_view();
  if(out_w<=0 || out_h<=0) {
    native_cpu_session.invalidateCompleted();
    return false;
  }
  layout(root.rect.w,root.rect.h,out_w,out_h,&dst,&sharp);
  return native_cpu_session.beginFrame(root,dst.w,dst.h,static_cast<uint8_t>(clear_index));
}

void Video::end_native_frame(bool presented)
{
  native_cpu_session.endFrame(presented && native_frame_submitted);
  native_frame_submitted=false;
  native_world_aim=false;
  native_frame_zoom=100;
}

void Video::restore_legacy_frame()
{
  if(!strict_indexed()) native_cpu_session.restoreLegacy(last_screen.render_view());
}

void    VD_sdl::present (void)
{
  native_frame_submitted=false;
  if(gameplay_redraw && !strict_indexed() && native_cpu_enabled() && gl_loss_pending()) {
    native_cpu_session.invalidateCompleted(); browser_next_frame(); return;
  }
  check_browser_gl_loss("present-before");
  if((!sdl_texture&&!gl_on)||(!screen_buf&&!indexed_binding))
    return;
  Uint64 pc0=SDL_GetPerformanceCounter();  // mods: fps
  Uint64 pc1;
  int out_w,out_h,sharp;
  SDL_Rect dst;
  bool indexed_submitted=false;
  bool cpu_submitted=false;
  const auto picture=last_screen.render_view();
  const bool native_cpu=ff_render::ScopedRenderTarget::nativeCpuOwns(picture);
  if(!native_cpu) native_cpu_session.invalidateCompleted();
  const bool indexed=ff_render::ScopedRenderTarget::owns(picture) && !native_cpu;
  ff_render::SurfaceView physical;
  const unsigned char* frame=screen_buf;
  int frame_w=width,frame_h=height,frame_stride=width;
  if(native_cpu) {
    physical=ff_render::ScopedRenderTarget::cpuPresentation(picture);
    frame_w=physical.rect.w; frame_h=physical.rect.h; frame_stride=physical.storage->stride();
    if(frame_stride!=frame_w) throw std::logic_error("native CPU presentation requires packed pixels");
    frame=physical.cpuRead();
    output_size(&out_w,&out_h);
    layout(width,height,out_w,out_h,&dst,&sharp);
    if(out_w<=0 || out_h<=0 || dst.w!=frame_w || dst.h!=frame_h) {
      native_cpu_session.invalidateCompleted(); browser_next_frame(); return;
    }
  }
  if(!indexed) ensure_picture_texture(frame_w,frame_h);
  if(gl_on)  // mods: gl. The upload, then the shader looks up the palette and scales.
  {
    if(!indexed) {
      if(strict_indexed()||!frame)
        throw std::logic_error("strict indexed presentation requires GPU scene");
      vd_gl_upload(frame,argb);
    }
    pc1=SDL_GetPerformanceCounter();
    Video::t_convert+=(double)(pc1-pc0)/SDL_GetPerformanceFrequency();
    output_size(&out_w,&out_h);
    if(Cmd_line::get_int("frame_trace",0)) {
      const int test_w=Cmd_line::get_int("gpu_test_window_w",0);
      const int test_h=Cmd_line::get_int("gpu_test_window_h",0);
      if((test_w||test_h)&&(out_w!=test_w||out_h!=test_h))
        throw std::logic_error("frame trace drawable dimensions differ from request");
    }
    // A minimized drawable cannot be laid out or presented. Still yield
    // to the browser: skipping the swap must not skip its frame pacing.
    if((native_root.storage || native_cpu) && (out_w<=0||out_h<=0)) {
      if(native_cpu) native_cpu_session.invalidateCompleted();
      Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();
      browser_next_frame();
      return;
    }
    layout(width,height,out_w,out_h,&dst,&sharp);
    // A resize between screen acquisition and presentation is deferred to
    // the next acquisition; never scale or destroy the completed native frame.
    if((native_root.storage &&
        (dst.w!=native_root.rect.w||dst.h!=native_root.rect.h)) ||
       (native_cpu && (dst.w!=frame_w||dst.h!=frame_h))) {
      if(native_cpu) native_cpu_session.invalidateCompleted();
      Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();
      browser_next_frame();
      return;
    }
    if(indexed) {
      // Share the physical presentation rectangle with the future native
      // target. The existing parity pass still owns its legacy-sized root.
      ff_gpu::RenderViewport viewport{};
      if(ff_gpu::viewport_from_world(out_w,out_h,dst.x,dst.y,dst.w,dst.h,
                                      screen_sx,screen_sy,viewport)) {
        ff_render::ScopedRenderTarget::present(last_screen.render_view(),argb,
          viewport.drawable_w,viewport.drawable_h,
          {viewport.x,viewport.y,viewport.w,viewport.h});
        indexed_submitted=true;
      } else if(out_w>0 && out_h>0 && dst.w>0 && dst.h>0)
        throw std::logic_error("invalid indexed presentation viewport");
    } else {
      const auto draws_before=vd_gl_performance().present_draws;
      vd_gl_draw(out_w,out_h,dst.x,dst.y,dst.w,dst.h,native_cpu?0:sharp);
      cpu_submitted=out_w>0 && out_h>0 && dst.w>0 && dst.h>0 &&
        vd_gl_performance().present_draws!=draws_before &&
        (!native_cpu || vd_gl_cpu_submission_ok());
    }
#ifndef __EMSCRIPTEN__
    // In a browser the canvas shows while the game waits for the next frame (browser_next_frame);
    // SDL's swap there would only yield once more (emscripten_sleep(0)).
    vd_gl_swap(sdl_window);
#endif
  }
  else
  {
    if(indexed)
      throw std::logic_error("GPU scene requires GL presentation");
    void *pixels;
    int pitch;
    if(SDL_LockTexture(sdl_texture,NULL,&pixels,&pitch)!=0)
      return;
    for (int y=0; y<frame_h; y++)
    {
      const unsigned char *src=frame+size_t(y)*frame_stride;
      unsigned *row=(unsigned*)((char*)pixels+y*pitch);
      int x=0;
      for (; x+4<=frame_w; x+=4)  // mods: four pixels a step (one 32-bit read)
      {
        unsigned int four;
        memcpy(&four,src+x,4);
        row[x]=argb[four&255];
        row[x+1]=argb[(four>>8)&255];
        row[x+2]=argb[(four>>16)&255];
        row[x+3]=argb[four>>24];
      }
      for (; x<frame_w; x++)
        row[x]=argb[src[x]];
    }
    SDL_UnlockTexture(sdl_texture);
    pc1=SDL_GetPerformanceCounter();
    Video::t_convert+=(double)(pc1-pc0)/SDL_GetPerformanceFrequency();

    output_size(&out_w,&out_h);
    layout(width,height,out_w,out_h,&dst,&sharp);
    // The drawable may have changed while converting the indexed texture.
    if(native_cpu && (out_w<=0 || out_h<=0 || dst.w!=frame_w || dst.h!=frame_h)) {
      native_cpu_session.invalidateCompleted();
      Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();
      browser_next_frame();
      return;
    }
    const int color_result=SDL_SetRenderDrawColor(sdl_renderer,0,0,0,255);
    // Mods: fill. A scale between whole multiples goes through fill_texture (see fill_screen).
    if(native_cpu) sharp=0;
    int k=sharp;
    if(sharp&&(!fill_texture||(fill_w!=width*k)||(fill_h!=height*k)))
    {
      if(fill_texture)
        SDL_DestroyTexture(fill_texture);
      fill_w=width*k;
      fill_h=height*k;
      fill_texture=SDL_CreateTexture(sdl_renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,fill_w,fill_h);
      if(fill_texture)
      {
        SDL_SetTextureScaleMode(fill_texture,SDL_ScaleModeLinear);
        SDL_SetTextureScaleMode(sdl_texture,SDL_ScaleModeNearest);
      }
    }
    bool draw_ok;
    if(sharp&&fill_texture&&(SDL_SetRenderTarget(sdl_renderer,fill_texture)==0))
    {
      draw_ok=SDL_RenderCopy(sdl_renderer,sdl_texture,NULL,NULL)==0;
      draw_ok=(SDL_SetRenderTarget(sdl_renderer,NULL)==0) && draw_ok;
      draw_ok=(SDL_RenderClear(sdl_renderer)==0) && draw_ok;
      draw_ok=(SDL_RenderCopy(sdl_renderer,fill_texture,NULL,&dst)==0) && draw_ok;
    }
    else
    {
      draw_ok=SDL_RenderClear(sdl_renderer)==0;
      draw_ok=(SDL_RenderCopy(sdl_renderer,sdl_texture,NULL,&dst)==0) && draw_ok;
    }
    if(native_cpu) draw_ok=draw_ok && color_result==0;
    if(!native_cpu || draw_ok) SDL_RenderPresent(sdl_renderer);
    cpu_submitted=draw_ok && out_w>0 && out_h>0 && dst.w>0 && dst.h>0;
  }
  Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();

  // The mouse works in window coordinates, which differ from the renderer's pixels on high-DPI
  // displays. Its clip rectangle is the picture (the original's was the full screen display).
  int win_w,win_h;
  SDL_GetWindowSize(sdl_window,&win_w,&win_h);
  int traced_input_zoom=0;
  if((out_w>0)&&(out_h>0))
  {
    RECT rc;
    // Mods: the mouse covers the stock 320 columns in the middle of a wide picture.
    int mx0=dst.x+(int)((long long)dst.w*Video::wide_extra/screen_sx);
    int mx1=dst.x+(int)((long long)dst.w*(Video::wide_extra+320)/screen_sx);
    rc.left  =(LONG)((long long)mx0*win_w/out_w);   // was dst.x
    rc.right =(LONG)((long long)mx1*win_w/out_w);   // was dst.x+dst.w
    rc.top   =(LONG)((long long)dst.y*win_h/out_h);
    rc.bottom=(LONG)((long long)(dst.y+dst.h)*win_h/out_h);
    const int input_zoom=ff_render::input_zoom_percent(
      (indexed_submitted && native_root.storage!=nullptr) || (native_cpu && cpu_submitted),gameplay_redraw && native_world_aim,native_frame_zoom);
    if(input_zoom>100) {
      const auto aim=ff_render::stock_input_viewport({dst.x,dst.y,dst.w,dst.h,0},
        screen_sx,screen_sy,320,screen_sy,input_zoom,out_w,out_h,win_w,win_h);
      if(!aim.valid()) throw std::logic_error("invalid native aiming viewport");
      rc.left=aim.x; rc.top=aim.y; rc.right=aim.x+aim.w; rc.bottom=aim.y+aim.h;
    }
    if((rc.right>rc.left)&&(rc.bottom>rc.top)&&memcmp(&rc,&mouse_rect,sizeof(rc)))
    {
      mouse_rect=rc;
      Comm::reinit_mouse(&rc,320,screen_sy);  // mods: was screen_sx
    }
    if(rc.right>rc.left && rc.bottom>rc.top) traced_input_zoom=input_zoom;
  }
  // In a browser the frame shows only when the game waits for the next one.
  browser_next_frame();
  if(indexed_submitted || cpu_submitted) {
    // A loss during the browser wait invalidates this submission. Leave the
    // sticky flag for the next full gameplay redraw; never certify this frame.
    if(gameplay_redraw && (native_cpu || (indexed_submitted && native_indexed())) &&
       gl_loss_pending()) {
      if(native_cpu) native_cpu_session.invalidateCompleted();
      return;
    }
    check_browser_gl_loss("present-after");
    presentation_submission_backend=indexed_submitted?
      (native_root.storage?"gpu-gl":"indexed-gl"):(native_cpu?(gl_on?"native-cpu-gl":"native-cpu-sdl"):(gl_on?"cpu-gl":"cpu-sdl"));
    ++presentation_submission_serial;
    if(Cmd_line::get_int("lifecycle_trace",0)==1) {
      MESSAGE("INPUTVIEWTRACE zoom=%d rect=%d,%d,%d,%d dst=%d,%d,%d,%d drawable=%d,%d window=%d,%d",
        traced_input_zoom,int(mouse_rect.left),int(mouse_rect.top),int(mouse_rect.right),int(mouse_rect.bottom),
        dst.x,dst.y,dst.w,dst.h,out_w,out_h,win_w,win_h);
    }
    if(native_cpu && cpu_submitted && gameplay_redraw && Cmd_line::get_int("resize_trace",0)) {
      MESSAGE("NATIVECPURESIZETRACE backend=%s drawable=%dx%d target=%dx%d",
        gl_on?"native-cpu-gl":"native-cpu-sdl",out_w,out_h,frame_w,frame_h);
    }
    if(indexed_submitted && gameplay_redraw && native_root.storage &&
       Cmd_line::get_int("resize_trace",0)) {
      static int prev_w=0,prev_h=0;
      static std::uint64_t prev_generation=0;
      const auto generation=vd_gl_scene_generation();
      if(out_w!=prev_w || out_h!=prev_h || generation!=prev_generation) {
        const auto stats=vd_gl_frame_transfers();
        char report[384];
        snprintf(report,sizeof(report),
          "RESIZETRACE drawable=%dx%d target=%dx%d generation=%llu legacy=%llu seed=%llu readback=%llu uploaded=%llu readpixels=%llu",
          out_w,out_h,native_root.rect.w,native_root.rect.h,
          (unsigned long long)generation,(unsigned long long)stats.legacy_uploads,
          (unsigned long long)stats.scene_seeds,(unsigned long long)stats.scene_readbacks,
          (unsigned long long)stats.uploaded_pixels,(unsigned long long)stats.readback_pixels);
        MESSAGE("%s",report);
        prev_w=out_w; prev_h=out_h; prev_generation=generation;
      }
    }
    if(indexed_submitted && gameplay_redraw && context_redraw_pending) {
      // Resource rebuilding alone does not establish that the first recovered
      // frame avoided a stale framebuffer upload or a readback.
      if(!same_frame_transfers(vd_gl_frame_transfers(),context_transfer_baseline))
        throw std::logic_error("unexpected framebuffer transfer before recovered gameplay presentation");
      context_redraw_pending=false;
      MESSAGE("CONTEXTTRACE transfers-unchanged legacy=0 seed=0 readback=0 uploaded=0 readpixels=0");
      MESSAGE("CONTEXTTRACE gameplay-present");
    }
  }
  native_frame_submitted=native_cpu && cpu_submitted && !gl_loss_pending();
  if(native_cpu && !native_frame_submitted) native_cpu_session.invalidateCompleted();
  if(indexed_submitted&&gameplay_redraw)
    hidpi_lifecycle_after_present();
}

// Saves the frame as it would be shown (after the palette) when Video::shot_interval is due.
void    VD_sdl::dump_frame (void)
{
  check_browser_gl_loss("dump_frame");
  static Uint32 next_shot=0;
  static int shots=0;
  if(!screen_buf&&!indexed_binding)
    return;
  if(Video::shot_every>0)
  {
    if(Video::frames%Video::shot_every!=0)
      return;
  }
  else
  {
    if(Video::shot_interval<=0)
      return;
    Uint32 now=SDL_GetTicks();
    if(next_shot==0)
      next_shot=now;
    if(!SDL_TICKS_PASSED(now,next_shot))
      return;
    next_shot=now+Video::shot_interval;
  }
  // Mods: scale. With Video::shot_downscale the frame is saved at 640x400, one pixel of each k*k
  // block, and only if every block is one colour (the scale invariance tests compare it with a
  // frame drawn at k=1).
  const bool native_cpu=ff_render::ScopedRenderTarget::nativeCpuOwns(last_screen.render_view());
  const auto cpu_bounds=native_cpu?ff_render::ScopedRenderTarget::physicalCaptureBounds(last_screen.render_view()):ff_render::Rect{};
  const int capture_w=native_cpu?cpu_bounds.w:native_root.storage?native_root.rect.w:width;
  const int capture_h=native_cpu?cpu_bounds.h:native_root.storage?native_root.rect.h:height;
  std::vector<uint8_t> captured;
  const unsigned char* frame=screen_buf;
  if(ff_render::ScopedRenderTarget::owns(last_screen.render_view())) {
    captured=native_cpu?ff_render::ScopedRenderTarget::capturePhysical(last_screen.render_view()):ff_render::ScopedRenderTarget::capture(last_screen.render_view());
    if(captured.size()!=size_t(capture_w)*capture_h)
      throw std::logic_error("GPU frame capture size mismatch");
    frame=captured.data();
  } else if(strict_indexed()) {
    throw std::logic_error("strict indexed frame capture requires GPU scene");
  }
  // Explicit test capture only: preserve palette indices, independently of
  // the palette-resolved BMP and without downscaling or stride padding.
  if(Cmd_line::get_int("shot_indices",0)) {
    char raw_name[_MAX_PATH+32];
    sprintf(raw_name,"%sframe_%06d.idx",Comm::pref_path,Video::frames);
    FILE* raw=fopen(raw_name,"wb");
    if(!raw) throw std::logic_error("cannot open indexed frame capture");
    const size_t count=size_t(capture_w)*capture_h;
    const size_t written=fwrite(frame,1,count,raw);
    const int closed=fclose(raw);
    if(written!=count || closed) throw std::logic_error("cannot save indexed frame capture");
  }
  int k=(!native_cpu&&!native_root.storage&&Video::shot_downscale&&(Screen::k>1)) ?Screen::k :1;
  int sw=capture_w/k, sh=capture_h/k;
  if(k>1)
    for (int y=0; y<capture_h; y++)
    {
      const unsigned char *row=frame+y*capture_w, *top=frame+(y/k*k)*capture_w;
      for (int x=0; x<capture_w; x++)
        if(row[x]!=top[x/k*k])
        {
          MESSAGE("frame %d not saved: the %dx%d block at %d,%d isn't one colour",
                  Video::frames,k,k,x/k*k,y/k*k);
          return;
        }
    }
  SDL_Surface *shot=SDL_CreateRGBSurfaceWithFormat(0,sw,sh,32,SDL_PIXELFORMAT_ARGB8888);
  if(!shot)
    return;
  for (int y=0; y<sh; y++)
  {
    const unsigned char *src=frame+(y*k)*capture_w;
    Uint32 *dst=(Uint32*)((char*)shot->pixels+y*shot->pitch);
    for (int x=0; x<sw; x++)
      dst[x]=argb[src[x*k]];
  }
  char name[_MAX_PATH+32];
  if(Video::shot_every>0)
    sprintf(name,"%sframe_%06d.bmp",Comm::pref_path,Video::frames);
  else
    sprintf(name,"%sframe_%04d.bmp",Comm::pref_path,shots++);
  if(SDL_SaveBMP(shot,name)==0)
    MESSAGE("frame saved: %s",name);
  SDL_FreeSurface(shot);
}

void    VD_sdl::show_screen (HDC hdc)
{
  (void)hdc;
  Video::frames++;
  dump_frame();
  present();
  if(Video::frame_proc)
    Video::frame_proc(Video::frames);
  if((Video::quit_frames>0)&&(Video::frames==Video::quit_frames))
  {
    SDL_Event quit;
    memset(&quit,0,sizeof(quit));
    quit.type=SDL_QUIT;
    SDL_PushEvent(&quit);
  }
}

void    VD_sdl::clear_screen (HDC hdc)
{
  (void)hdc;
  check_browser_gl_loss("clear_screen");
  if(ff_render::ScopedRenderTarget::owns(last_screen.render_view())) {
    ff_render::Command clear(ff_render::Operation::clear,last_screen.render_view());
    ff_render::executeScreenCommand(clear);
  } else if(screen_buf)
    memset(screen_buf,0,(size_t)width*height);
  present();
}
