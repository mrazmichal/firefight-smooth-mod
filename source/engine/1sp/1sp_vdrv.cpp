#include "1sp_viewport.h"
#include "1sp_hdrs.h"
#include "1sp_vide.h"
#include "1sp_gl.h"
#include "1sp_gpu_backend.h"
#include "1sp_gpu_geometry.h"
#include <compat/browser.h>
#include <SDL.h>
#include <1ba.h>
#include <1rg.h>
#include <algorithm>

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
// Mods: fill. The picture is scaled up by whole pixels to a size over the window's and then
// smoothly down to it ("sharp bilinear"), so the pixels stay sharp and even; only their edges get a
// one-pixel blend. The SDL renderer fallback keeps its fill_texture for that.
static SDL_Texture  *fill_texture;  // the whole multiple, scaled down to the window
static int           fill_w, fill_h;
// The game draws on the GPU (1sp_gl.cpp, the scene GPU scene) whenever a GL context is available.
// A GL that can't start (context, shaders) falls back to the CPU framebuffer and the SDL renderer
// by itself; headless runs use the CPU framebuffer too.
static std::unique_ptr<ff_render::GpuBackend> indexed_backend;
static std::unique_ptr<ff_render::ScopedRenderTarget> indexed_binding;
static ff_render::SurfaceView indexed_root;
static ff_render::SurfaceView scene_root;
static std::unique_ptr<ff_render::SceneCommandBackend> scene_backend;
static bool gpu_scene=false;
static bool scene_fixed_target=false;
static bool scene_indexed() { return gpu_scene; }
// Experimental: render at the original hires art grid, then upscale once.
// Keep this independent of Screen::k, which expands legacy coordinates.
static bool scene_low_resolution()
{
  static const bool enabled=Cmd_line::get_int("render_low",1)==1;
  return enabled||Video::half_render_resolution;
}
static int           gl_on;          // the window has a GL context and the shader
static int           window_wanted;  // create_window was called (not headless); opened on first use
static char          window_title[256];
static bool gameplay_redraw=false;
static bool context_redraw_pending=false;
static VdGlFrameTransfers context_transfer_baseline;
static bool same_frame_transfers(const VdGlFrameTransfers& a,const VdGlFrameTransfers& b)
{
  return a.legacy_uploads==b.legacy_uploads &&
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
  scene_backend.reset();
  indexed_backend.reset();
  if(scene_root.storage && indexed_root.storage)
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
  // 200 half-res rows shown at the desktop's aspect.
  double rows=200.0;
  return (int)(rows*desktop_mode.w/desktop_mode.h+0.5);
}

int Video::display_refresh_rate()
{
  SDL_DisplayMode mode{};
  const int display=sdl_window?SDL_GetWindowDisplayIndex(sdl_window):0;
  if(display>=0 && SDL_GetCurrentDisplayMode(display,&mode)==0 && mode.refresh_rate>0)
    return mode.refresh_rate;
  return 60;
}

bool Video::presentation_paced()
{
#ifdef FF_BROWSER
  return true; // browser_next_frame already waits for rAF after presentation
#else
  if(!sdl_window || (SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_MINIMIZED))
    return false;
  if(gl_on)
    return SDL_GL_GetSwapInterval()!=0;
  SDL_RendererInfo info{};
  return sdl_renderer && SDL_GetRendererInfo(sdl_renderer,&info)==0 &&
         (info.flags&SDL_RENDERER_PRESENTVSYNC)!=0;
#endif
}

int vd_sdl_fill (void)
{
  return 1;  // the picture always fills the window or screen
}

// Mods: scale. The whole multiple of the picture that fits the window or the screen: so many
// pixels of the framebuffer for each pixel of the 640x400 picture. At most 3 (2 in a browser);
// without fill only a factor of the multiple, so the picture still shows at a whole multiple.
int vd_sdl_auto_scale (void)
{
  open_window();
  if(!sdl_window||(!sdl_renderer&&!gl_on))
    return 1;
  int pw=screen_sx*2, ph=400;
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
  if(Video::fullscreen)  // mods: full screen, set after the window was made
  {
    if(!(SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_FULLSCREEN_DESKTOP))
      SDL_SetWindowFullscreen(sdl_window,SDL_WINDOW_FULLSCREEN_DESKTOP);
    return;
  }
  int w,h;
  SDL_GetWindowSize(sdl_window,&w,&h);
  int base_h=400;
  int nw=(int)((long long)screen_sx*2*h/base_h);
  if(nw!=w)
  {
    SDL_SetWindowSize(sdl_window,nw,h);
    SDL_SetWindowPosition(sdl_window,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED);
  }
}

// Port: the window opens on first use (open_window), when the settings are known: the registry
// starts after create_window.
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
  int base_w=screen_sx*2, base_h=400;  // mods: was 640
  int scale=2;
  if(desktop_mode.w>0)
    while((scale>1)&&((base_w*scale>desktop_mode.w*9/10)||(base_h*scale>desktop_mode.h*9/10)))
      scale--;
  int window_w=base_w*scale,window_h=base_h*scale;
  Uint32 flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI;
  if(Video::fullscreen)
    flags|=SDL_WINDOW_FULLSCREEN_DESKTOP;
  {
    vd_gl_attributes();
    sdl_window=SDL_CreateWindow(window_title,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
      window_w,window_h,flags|SDL_WINDOW_OPENGL);
    const char *error=SDL_GetError();
    if(sdl_window&&vd_gl_init(sdl_window,&error))
    {
#ifndef __EMSCRIPTEN__
#ifdef NDEBUG
      vd_gl_set_checks(false);
#else
      vd_gl_set_checks(true);
#endif
#endif
      gl_on=1;
      gpu_scene=true;
      SYSINFO("video: OpenGL %s, %s", (char*)vd_gl_info(), Video::fullscreen ?"full screen" :"window");
    }
    else
    {
      SYSINFO("video: OpenGL not available (%s), using the SDL renderer", (char*)error);
      if(sdl_window)
        SDL_DestroyWindow(sdl_window);
      sdl_window=NULL;
      SDL_GL_ResetAttributes();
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

// Rebuild only at screen acquisition, never while presenting a completed
// command stream. Minimized windows keep the last valid target.
static bool refresh_scene_target(int picture_w,int picture_h)
{
  int dw,dh,sharp;
  SDL_Rect dst;
  output_size(&dw,&dh);
  if(dw<=0||dh<=0) return false;
  layout(picture_w,picture_h,dw,dh,&dst,&sharp);
  const bool low=scene_low_resolution();
  const int scale=Video::half_render_resolution?1:2;
  const int rw=low?screen_sx*scale:dst.w, rh=low?screen_sy*scale:dst.h;
  ff_gpu::RenderViewport viewport{};
  // The internal viewport is independent of the window in low-res mode.
  if(!ff_gpu::viewport_from_world(low?rw:dw,low?rh:dh,low?0:dst.x,low?0:dst.y,
                                  rw,rh,screen_sx,screen_sy,viewport)) return false;
  if(scene_root.storage && scene_root.rect.w==rw && scene_root.rect.h==rh && scene_fixed_target==low)
    return true;
  // Preserve the logical token and its views; retire the drawable generation
  // before allocating the replacement. No seed/readback on resize.
  indexed_binding.reset();
  scene_backend.reset();
  const auto retired=scene_root;
  const auto generation=vd_gl_scene_generation();
  const auto transfers=vd_gl_frame_transfers();
  indexed_backend->end();
  scene_root=ff_render::SurfaceView();
  scene_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
    rw,rh,rw,ff_render::Role::gpu));
  indexed_backend->begin(scene_root,0);
  if(retired.storage && (retired.storage->valid() ||
       retired.generation==retired.storage->generation() || vd_gl_scene_generation()==generation ||
       !same_frame_transfers(transfers,vd_gl_frame_transfers())))
    throw std::logic_error("scene resize failed generation or transfer contract");
  indexed_root.storage->gpuWritten();
  scene_backend=std::make_unique<ff_render::SceneCommandBackend>(
    indexed_root,scene_root,*indexed_backend,viewport,low);
  scene_fixed_target=low;
  SYSINFO("scene GPU render target %dx%d (low resolution %d)",rw,rh,int(low));
  indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(
    indexed_root,scene_root,*scene_backend);
  return true;
}

// Enter the redraw scope before acquiring the screen. Do not recover in
// arbitrary UI/partial-screen drawing or resume a lost command stream.
static void vd_sdl_begin_gameplay_redraw()
{
  if(gl_loss_pending() && scene_indexed()) {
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
    scene_backend.reset();
    MESSAGE("WebGL recovery: rebuilding presentation resources");
    if(!vd_gl_restore_presentation()) {
      MESSAGE("WebGL recovery: presentation rebuild failed: %s", (char*)vd_gl_scene_error());
      throw std::logic_error("cannot restore WebGL presentation resources");
    }
    indexed_backend.reset();
    indexed_root.storage->invalidateGpu();
    scene_root=ff_render::SurfaceView();
    indexed_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
      picture_w,picture_h,picture_w,ff_render::Role::gpu));
    indexed_backend=std::make_unique<ff_render::GpuBackend>();
    MESSAGE("WebGL recovery: rebuilding indexed drawable");
    if(!refresh_scene_target(picture_w,picture_h) ||
       vd_gl_scene_generation()==old_generation)
      throw std::logic_error("cannot rebuild scene GPU scene after WebGL loss");
    Spr::prepare_gpu_atlas();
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

static void vd_sdl_end_gameplay_redraw() noexcept
{
  gameplay_redraw=false;
}

Video::EndRedraw::EndRedraw()
{
  vd_sdl_begin_gameplay_redraw();
}

Video::EndRedraw::~EndRedraw() noexcept
{
  vd_sdl_end_gameplay_redraw();
}

void    VD_sdl::init(int x, int y)
{
  width=x;
  height=y;
  memset(&mouse_rect,0,sizeof(mouse_rect));  // Video::get_screen gave the framebuffer area
  open_window();
  if(scene_indexed()&&(!gl_on||Video::headless))
    throw std::logic_error("strict indexed renderer requires a GL drawable");
  if(scene_indexed()) {
    if(Video::mode_flag!=Spr::hires)
      throw std::logic_error("strict indexed renderer requires hires GL");
    indexed_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
      width,height,width,ff_render::Role::gpu));
    indexed_backend=std::make_unique<ff_render::GpuBackend>();
    if(scene_indexed()) {
      if(!refresh_scene_target(width,height))
        throw std::logic_error("scene indexed renderer requires positive drawable");
      MESSAGE("scene GPU scene active");
    } else {
      indexed_backend->begin(indexed_root,0);
      indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(
        indexed_root,*indexed_backend);
    }
    last_screen.init_visual(indexed_root,screen_sx,screen_sy,Video::mode_flag);
  } else {
    screen_buf=(unsigned char*)Heap::alloc(x*y,"main screen");
  }
  if(!scene_indexed()&&gl_on&&!vd_gl_texture(x,y))
    FAILURE2(Spr_error::ddraw_failure,"cannot create the %dx%d GL texture",x,y);
  if(sdl_renderer)
  {
    sdl_texture=SDL_CreateTexture(sdl_renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,x,y);
    if(!sdl_texture)
      FAILURE2(Spr_error::ddraw_failure,"cannot create texture: %s",(char*)SDL_GetError());
  }
  if(!scene_indexed()) { texture_w=x; texture_h=y; }
  for (int i=0; i<256; i++)
    argb[i]=::argb(0,0,0);
}

void    VD_sdl::quit(int changemode)
{
  texture_w=texture_h=0;
  context_redraw_pending=false;
  // Exit/mode changes can follow a lost-context event without another
  // render boundary. Never issue deletes against that context.
  const bool lost=gl_loss_pending();
  if(lost) vd_gl_quit_lost();
  indexed_binding.reset();
  scene_backend.reset();
  indexed_backend.reset();
  if(scene_root.storage) {
    indexed_root.storage->invalidateGpu();
    scene_root=ff_render::SurfaceView();
  }
  if(indexed_root.storage) {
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

static void sync_rgb_palette()
{
  if(!vd_gl_rgb_enabled()) return;
  VdGlCpuScope profile(VdGlCpuPhase::palette);
  static unsigned char previous[sizeof(Video::vpalette)]{};
  static unsigned variants[10*256]{};
  static int previous_active=-1;
  static bool valid=false;
  const bool changed=!valid || std::memcmp(previous,Video::vpalette,sizeof(previous))!=0;
  if(!changed && previous_active==Video::vpalette_num) return;
  if(changed) {
    std::memcpy(previous,Video::vpalette,sizeof(previous));
    valid=true;
  }
  if(changed) for(int p=0;p<10;++p) for(int i=0;i<256;++i) {
    if(i>=10 && i<246) {
      Color& c=Video::vpalette[p][i];
      variants[p*256+i]=::argb(c.rval()*4,c.gval()*4,c.bval()*4);
    } else {
      const auto* c=static_colors[i<10?i:i-236];
      variants[p*256+i]=::argb(c[0],c[1],c[2]);
    }
  }
  vd_gl_rgb_palette(variants,Video::vpalette_num);
  previous_active=Video::vpalette_num;
}

// The palette holds 6-bit components; like the original, the output is component*4 (0..252).
void    VD_sdl::update_palette (Color *palette, char *gamma)
{
  vd_gl_rgb_gamma(gamma);
  sync_rgb_palette();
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
  VdGlCpuScope profile(VdGlCpuPhase::acquire);
  check_browser_gl_loss("get_screen");
  sync_rgb_palette();
  // Explicit strict integration path, not the default GL CPU presentation.
  // Headless/Node keep their CPU-only device.
  if(scene_indexed()) {
    if(!gl_on || mode!=Spr::hires || Video::headless)
      throw std::logic_error("strict indexed renderer requires hires GL");
    if(scene_indexed()) refresh_scene_target(width,height);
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
// smaller than the picture. Square pixels.
// Mods: fill. *sharp is the whole multiple the picture is scaled up to before it is scaled down
// to dst (see fill_screen), 0 for a plain nearest copy.
static void layout (int width, int height, int out_w, int out_h, SDL_Rect *dst, int *sharp)
{
  const auto view=ff_render::picture_viewport(width,height,out_w,out_h,
    false,vd_sdl_fill()!=0);
  *dst={view.x,view.y,view.w,view.h};
  *sharp=view.sharp;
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

void    VD_sdl::present (void)
{
  check_browser_gl_loss("present-before");
  if((!sdl_texture&&!gl_on)||(!screen_buf&&!indexed_binding))
    return;
  Uint64 pc0=SDL_GetPerformanceCounter();  // mods: fps
  Uint64 pc1;
  int out_w,out_h,sharp;
  SDL_Rect dst;
  bool indexed_submitted=false;
  const auto picture=last_screen.render_view();
  const bool indexed=ff_render::ScopedRenderTarget::gpuOwns(picture);
  const unsigned char* frame=screen_buf;
  if(!indexed) ensure_picture_texture(width,height);
  if(gl_on)  // The upload, then the shader looks up the palette and scales.
  {
    if(!indexed) {
      if(scene_indexed()||!frame)
        throw std::logic_error("strict indexed presentation requires GPU scene");
      vd_gl_upload(frame,argb);
    }
    pc1=SDL_GetPerformanceCounter();
    Video::t_convert+=(double)(pc1-pc0)/SDL_GetPerformanceFrequency();
    output_size(&out_w,&out_h);
    // A minimized drawable cannot be laid out or presented. Still yield
    // to the browser: skipping the swap must not skip its frame pacing.
    if(scene_root.storage && (out_w<=0||out_h<=0)) {
      Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();
      browser_next_frame();
      return;
    }
    layout(width,height,out_w,out_h,&dst,&sharp);
    // A resize between screen acquisition and presentation is deferred to
    // the next acquisition; never scale or destroy the completed scene frame.
    if(scene_root.storage && !scene_fixed_target &&
       (dst.w!=scene_root.rect.w||dst.h!=scene_root.rect.h)) {
      Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();
      browser_next_frame();
      return;
    }
    if(indexed) {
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
      vd_gl_draw(out_w,out_h,dst.x,dst.y,dst.w,dst.h,sharp);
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
    for (int y=0; y<height; y++)
    {
      const unsigned char *src=frame+size_t(y)*width;
      unsigned *row=(unsigned*)((char*)pixels+y*pitch);
      int x=0;
      for (; x+4<=width; x+=4)  // mods: four pixels a step (one 32-bit read)
      {
        unsigned int four;
        memcpy(&four,src+x,4);
        row[x]=argb[four&255];
        row[x+1]=argb[(four>>8)&255];
        row[x+2]=argb[(four>>16)&255];
        row[x+3]=argb[four>>24];
      }
      for (; x<width; x++)
        row[x]=argb[src[x]];
    }
    SDL_UnlockTexture(sdl_texture);
    pc1=SDL_GetPerformanceCounter();
    Video::t_convert+=(double)(pc1-pc0)/SDL_GetPerformanceFrequency();

    output_size(&out_w,&out_h);
    layout(width,height,out_w,out_h,&dst,&sharp);
    SDL_SetRenderDrawColor(sdl_renderer,0,0,0,255);
    // Mods: fill. A scale between whole multiples goes through fill_texture.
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
    if(sharp&&fill_texture&&(SDL_SetRenderTarget(sdl_renderer,fill_texture)==0))
    {
      SDL_RenderCopy(sdl_renderer,sdl_texture,NULL,NULL);
      SDL_SetRenderTarget(sdl_renderer,NULL);
      SDL_RenderClear(sdl_renderer);
      SDL_RenderCopy(sdl_renderer,fill_texture,NULL,&dst);
    }
    else
    {
      SDL_RenderClear(sdl_renderer);
      SDL_RenderCopy(sdl_renderer,sdl_texture,NULL,&dst);
    }
    SDL_RenderPresent(sdl_renderer);
  }
  Video::t_present+=(double)(SDL_GetPerformanceCounter()-pc1)/SDL_GetPerformanceFrequency();

  // The mouse works in window coordinates, which differ from the renderer's pixels on high-DPI
  // displays. Its clip rectangle is the picture (the original's was the full screen display).
  int win_w,win_h;
  SDL_GetWindowSize(sdl_window,&win_w,&win_h);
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
    if((rc.right>rc.left)&&(rc.bottom>rc.top)&&memcmp(&rc,&mouse_rect,sizeof(rc)))
    {
      mouse_rect=rc;
      Comm::reinit_mouse(&rc,320,screen_sy);  // mods: was screen_sx
    }
  }
  // In a browser the frame shows only when the game waits for the next one.
  vd_gl_profile_finish();
  browser_next_frame();
  if(indexed_submitted) {
    // A loss during the browser wait invalidates this submission. Leave the
    // sticky flag for the next full gameplay redraw; never certify this frame.
    if(gameplay_redraw && scene_indexed() && gl_loss_pending())
      return;
    check_browser_gl_loss("present-after");
    if(gameplay_redraw && context_redraw_pending) {
      // Resource rebuilding alone does not establish that the first recovered
      // frame avoided a stale framebuffer upload or a readback.
      if(!same_frame_transfers(vd_gl_frame_transfers(),context_transfer_baseline))
        throw std::logic_error("unexpected framebuffer transfer before recovered gameplay presentation");
      context_redraw_pending=false;
    }
  }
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
  const int capture_w=scene_root.storage?scene_root.rect.w:width;
  const int capture_h=scene_root.storage?scene_root.rect.h:height;
  std::vector<uint8_t> captured;
  std::vector<unsigned> rgb_capture;
  const unsigned char* frame=screen_buf;
  if(vd_gl_rgb_enabled() && ff_render::ScopedRenderTarget::gpuOwns(last_screen.render_view())) {
    rgb_capture.resize(size_t(capture_w)*capture_h);
    if(!vd_gl_rgb_capture(rgb_capture.data(),capture_w,capture_h))
      throw std::logic_error("RGB frame capture failed");
  } else if(ff_render::ScopedRenderTarget::gpuOwns(last_screen.render_view())) {
    captured=ff_render::ScopedRenderTarget::capture(last_screen.render_view());
    if(captured.size()!=size_t(capture_w)*capture_h)
      throw std::logic_error("GPU frame capture size mismatch");
    frame=captured.data();
  }
  const int k=1;
  const int sw=capture_w, sh=capture_h;
  SDL_Surface *shot=SDL_CreateRGBSurfaceWithFormat(0,sw,sh,32,SDL_PIXELFORMAT_ARGB8888);
  if(!shot)
    return;
  for (int y=0; y<sh; y++)
  {
    Uint32 *dst=(Uint32*)((char*)shot->pixels+y*shot->pitch);
    if(!rgb_capture.empty()) std::copy_n(rgb_capture.data()+size_t(y)*capture_w,sw,dst);
    else {
      const unsigned char *src=frame+(y*k)*capture_w;
      for (int x=0; x<sw; x++) dst[x]=argb[src[x*k]];
    }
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
  sync_rgb_palette();
  if(ff_render::ScopedRenderTarget::gpuOwns(last_screen.render_view())) {
    ff_render::Command clear(ff_render::Operation::clear,last_screen.render_view());
    ff_render::executeScreenCommand(clear);
  } else if(screen_buf)
    memset(screen_buf,0,(size_t)width*height);
  present();
}
