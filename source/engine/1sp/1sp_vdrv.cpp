#include "1sp_viewport.h"
#include "1sp_native_cpu.h"
#include "1sp_hdrs.h"
#include "1sp_vide.h"
#include "1sp_gl.h"
#include "1sp_gpu_backend.h"
#include <compat/browser.h>
#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>
#include <emscripten/html5_webgl.h>
#endif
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
static int texture_w, texture_h;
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
// Explicitly destroyed on video-mode teardown, before the borrowed picture.
static ff_render::NativeCpuSession native_session;
static int native_frame_zoom=100;
static bool native_world_aim=false;
// Submission evidence for the current native frame, not merely copy2vga return.
static bool native_frame_submitted=false;
static bool strict_indexed (void)
{
  // CPU integration: GL is only a presentation backend, never a rasterizer.
  return false;
}
// Event callbacks only record state; all GL work stays on the presentation path.
#ifdef __EMSCRIPTEN__
static bool webgl_recovery_pending=false;
static EM_BOOL webgl_lost(int, const void*, void*) {
  webgl_recovery_pending=true;
  return EM_TRUE; // prevent default: allow browser restoration
}
#endif
static int           gl_on;          // the window has a GL context and the shader
static int           window_wanted;  // create_window was called (not headless); opened on first use
static char          window_title[256];
static void open_window (void);
static void output_size (int *w, int *h);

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
  // Twice the game resolution, or the largest whole multiple that fits on the desktop.
  int base_w=screen_sx*2, base_h=Video::stretch_43 ?480 :400;  // mods: was 640
  int scale=2;
  if(desktop_mode.w>0)
    while((scale>1)&&((base_w*scale>desktop_mode.w*9/10)||(base_h*scale>desktop_mode.h*9/10)))
      scale--;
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
      base_w*scale,base_h*scale,flags|SDL_WINDOW_OPENGL);
    const char *error=SDL_GetError();
    if(sdl_window&&vd_gl_init(sdl_window,&error))
    {
      gl_on=1;
#ifdef __EMSCRIPTEN__
      webgl_recovery_pending=false;
      emscripten_set_webglcontextlost_callback("#canvas",nullptr,EM_TRUE,webgl_lost);
#endif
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

void    VD_sdl::init(int x, int y)
{
  width=x;
  height=y;
  memset(&mouse_rect,0,sizeof(mouse_rect));  // Video::get_screen gave the framebuffer area
  open_window();
  if(strict_indexed()&&(!gl_on||Video::headless))
    throw std::logic_error("strict indexed renderer requires a GL drawable");
  if(strict_indexed()) {
    if(Video::mode_flag!=Spr::hires)
      throw std::logic_error("strict indexed renderer requires hires GL");
    indexed_root=ff_render::SurfaceView(std::make_shared<ff_render::SurfaceStorage>(
      width,height,width,ff_render::Role::visual));
    indexed_backend=std::make_unique<ff_render::GpuBackend>();
    indexed_backend->begin(indexed_root,0);
    indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(
      indexed_root,*indexed_backend);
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
  texture_w=x; texture_h=y;
  for (int i=0; i<256; i++)
    argb[i]=::argb(0,0,0);
}

void    VD_sdl::quit(int changemode)
{
  native_session.reset();
  indexed_binding.reset();
  indexed_backend.reset();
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
  texture_w=texture_h=0;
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
  // Explicit strict integration path, not the default GL CPU presentation.
  // Headless/Node keep their CPU-only device.
  if(strict_indexed()) {
    if(!gl_on || mode!=Spr::hires || Video::headless)
      throw std::logic_error("strict indexed renderer requires hires GL");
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
  const auto p=ff_render::picture_viewport(width,height,out_w,out_h,
                                         Video::stretch_43!=0,vd_sdl_fill()!=0);
  *dst={p.x,p.y,p.w,p.h};
  *sharp=p.sharp;
}

// The indexed upload texture belongs to presentation, not scene rasterization.
// A failed replacement must not be mistaken for a valid same-size texture.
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

// Keep the activation gate closed until CPU-0/1 and raw-access audits pass.
// This is intentionally not a user-selectable option yet.
bool Video::begin_native_frame(Screen& picture,int clear_index)
{
  native_frame_zoom=100;
  native_world_aim=false;
  native_frame_submitted=false;
  constexpr bool validated_native_mission=false;
  if(!validated_native_mission || headless || mode_flag!=Spr::hires ||
     !sdl_window || (!gl_on && !sdl_renderer)) {
    // A rejected acquisition hands rendering back to the legacy picture.
    // Its next presentation may fail or be skipped entirely.
    native_session.invalidateCompleted();
    return false;
  }
  if(&picture!=&last_screen)
    throw std::logic_error("native mission requires video picture root");
  int out_w,out_h,sharp;
  SDL_Rect dst;
  output_size(&out_w,&out_h);
  const auto& root=picture.render_view();
  layout(root.rect.w,root.rect.h,out_w,out_h,&dst,&sharp);
  return native_session.beginFrame(root,dst.w,dst.h,static_cast<uint8_t>(clear_index));
}

bool Video::begin_native_world(Screen& picture,int &extra_x,int &extra_y)
{
  extra_x=extra_y=0;
  // Environmental coverage and input alignment still require validation.
  constexpr bool validated_zoom=false;
  if(!validated_zoom || !ff_render::ScopedRenderTarget::nativeCpuOwns(picture.render_view())) return false;
  const int percent=int(Cmd_line::get_int("zoom",100));
  const auto extent=ff_render::zoom_extent(320+2*wide_extra,200,percent);
  if(!extent.valid() || extent.percent==100) return false;
  if(!native_session.beginWorld(picture.render_view(),extent.percent)) return false;
  native_frame_zoom=extent.percent;
  extra_x=extent.gatherExtraX(); extra_y=extent.gatherExtraY();
  return true;
}

void Video::native_world_margins(Screen& picture,int &extra_x,int &extra_y)
{
  extra_x=extra_y=0;
  if(!ff_render::ScopedRenderTarget::expandedWorld(picture.render_view())) return;
  const auto extent=ff_render::zoom_extent(320+2*wide_extra,200,int(Cmd_line::get_int("zoom",100)));
  if(extent.valid()) { extra_x=extent.gatherExtraX(); extra_y=extent.gatherExtraY(); }
}

void Video::native_world_input(bool aiming) noexcept
{
  native_world_aim=aiming;
}

void Video::end_native_world() noexcept
{
  native_session.endWorld();
}

void Video::end_native_frame(bool presented)
{
  native_session.endFrame(presented && native_frame_submitted);
  native_frame_submitted=false;
  native_world_aim=false;
  native_frame_zoom=100;
}

void Video::restore_legacy_frame()
{
  native_session.restoreLegacy(last_screen.render_view());
}

void    VD_sdl::present (void)
{
  native_frame_submitted=false;
#ifdef __EMSCRIPTEN__
  if(gl_on) {
    if(vd_gl_context_lost()) {
      webgl_recovery_pending=true;
      native_session.invalidateCompleted();
      browser_next_frame();
      return;
    }
    if(webgl_recovery_pending) {
      if(!vd_gl_restore_cpu_presentation())
        throw std::logic_error("cannot restore WebGL presentation resources");
      texture_w=texture_h=0;
      webgl_recovery_pending=false;
      MESSAGE("video: WebGL presentation restored");
    }
  }
#endif
  if((!sdl_texture&&!gl_on)||(!screen_buf&&!indexed_binding)) {
    native_session.invalidateCompleted();
    return;
  }
  Uint64 pc0=SDL_GetPerformanceCounter();  // mods: fps
  Uint64 pc1;
  int out_w,out_h,sharp;
  SDL_Rect dst;
  const auto& picture=last_screen.render_view();
  const bool native=ff_render::ScopedRenderTarget::nativeCpuOwns(picture);
  if(!native) native_session.invalidateCompleted();
  bool submission_ok=true;
  const bool indexed=ff_render::ScopedRenderTarget::owns(picture) && !native;
  const unsigned char* frame=screen_buf;
  int frame_w=width,frame_h=height,frame_stride=width;
  // Keep the view alive across the immediate presentation borrow.
  ff_render::SurfaceView physical;
  if(native) {
    physical=ff_render::ScopedRenderTarget::cpuPresentation(picture);
    frame_w=physical.rect.w; frame_h=physical.rect.h;
    frame_stride=physical.storage->stride();
    if(frame_stride!=frame_w)
      throw std::logic_error("native presentation requires packed pixels");
    frame=physical.cpuRead();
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
    layout(width,height,out_w,out_h,&dst,&sharp);
    if(indexed)
      ff_render::ScopedRenderTarget::present(last_screen.render_view(),argb,out_w,out_h,
                                            {dst.x,dst.y,dst.w,dst.h});
    else vd_gl_draw(out_w,out_h,dst.x,dst.y,dst.w,dst.h,native?0:sharp);
    if(native) submission_ok=vd_gl_cpu_submission_ok();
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
    const int color_result=SDL_SetRenderDrawColor(sdl_renderer,0,0,0,255);
    // Mods: fill. A scale between whole multiples goes through fill_texture (see fill_screen).
    if(native) sharp=0; // native pixels are already sampled at output resolution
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
      const int clear_result=SDL_RenderClear(sdl_renderer);
      const int copy_result=SDL_RenderCopy(sdl_renderer,sdl_texture,NULL,&dst);
      if(native) submission_ok=color_result==0 && clear_result==0 && copy_result==0;
    }
    if(!native || submission_ok) SDL_RenderPresent(sdl_renderer);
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
    const int input_zoom=ff_render::input_zoom_percent(native,native_world_aim,native_frame_zoom);
    if(input_zoom>100) {
      const auto aim=ff_render::stock_input_viewport({dst.x,dst.y,dst.w,dst.h,0},screen_sx,screen_sy,320,200,
          input_zoom,out_w,out_h,win_w,win_h);
      if(aim.valid()) { rc.left=aim.x; rc.top=aim.y; rc.right=aim.x+aim.w; rc.bottom=aim.y+aim.h; }
    }
    if((rc.right>rc.left)&&(rc.bottom>rc.top)&&memcmp(&rc,&mouse_rect,sizeof(rc)))
    {
      mouse_rect=rc;
      Comm::reinit_mouse(&rc,320,screen_sy);  // mods: was screen_sx
    }
  }
  // In a browser the frame shows only when the game waits for the next one.
  browser_next_frame();
  if(native && submission_ok && out_w>0 && out_h>0 && dst.w>0 && dst.h>0)
    native_frame_submitted=true;
}

// Saves the frame as it would be shown (after the palette) when Video::shot_interval is due.
void    VD_sdl::dump_frame (void)
{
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
  std::vector<uint8_t> captured;
  const unsigned char* frame=screen_buf;
  const auto& picture=last_screen.render_view();
  const bool native=ff_render::ScopedRenderTarget::nativeCpuOwns(picture);
  int capture_w=width,capture_h=height;
  if(native) {
    const auto bounds=ff_render::ScopedRenderTarget::physicalCaptureBounds(picture);
    capture_w=bounds.w; capture_h=bounds.h;
    captured=ff_render::ScopedRenderTarget::capturePhysical(picture);
    if(capture_w<=0 || capture_h<=0 ||
       captured.size()!=size_t(capture_w)*capture_h)
      throw std::logic_error("native frame capture size mismatch");
    frame=captured.data();
  } else if(ff_render::ScopedRenderTarget::owns(picture)) {
    captured=ff_render::ScopedRenderTarget::capture(picture);
    if(captured.size()!=size_t(width)*height)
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
  // Native captures are already physical pixels; legacy block parity does not apply.
  int k=(!native&&Video::shot_downscale&&(Screen::k>1)) ?Screen::k :1;
  int sw=capture_w/k, sh=capture_h/k;
  if(k>1)
    for (int y=0; y<capture_h; y++)
    {
      const unsigned char *row=frame+size_t(y)*capture_w, *top=frame+size_t(y/k*k)*capture_w;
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
    const unsigned char *src=frame+size_t(y*k)*capture_w;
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
  if(ff_render::ScopedRenderTarget::owns(last_screen.render_view())) {
    ff_render::Command clear(ff_render::Operation::clear,last_screen.render_view());
    ff_render::executeScreenCommand(clear);
  } else if(screen_buf)
    memset(screen_buf,0,(size_t)width*height);
  present();
}
