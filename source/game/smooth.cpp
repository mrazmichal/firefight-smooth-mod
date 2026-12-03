// Mods: smooth scrolling (smooth.h). Code written for the port, 0BSD (LICENSE).
// MSVC needs the CRT math declarations before the legacy headers define _INC_MATH.
#ifdef _MSC_VER
#include <math.h>
#endif
#include <1sp_visual_phase.h>
#include <1sp_renderer_config.h>
#include "headers.h"
#include <SDL.h>
#include <typeinfo>

int Smooth::smooth_mode=Smooth::OFF;
int Smooth::frame_active=0;
int Smooth::in_main_loop=0;

namespace {

// Positions in 16.16 units, as Posit keeps them.
const long long ONE=65536;
const long long MAX_OBJECT_STEP=32*ONE;  // a longer step is a jump (teleport, wrap): no blend
const long long MAX_CAMERA_STEP=64*ONE;
const int IDS=NoNet::max_users+1;

struct Spot
{
  long long x,y;
};

// What each drawn object's position was after a step, keyed by the object's address (and its
// class: FastAlloc reuses addresses).
struct Entry
{
  Visible *v;
  const std::type_info *type;
  Spot p;
};

enum {TABLE_SIZE=2048};  // a power of two, over View::max_objects twice

struct Step
{
  int frame;            // KbdStat::local_frame() of that step, -1 when empty
  Myship *linear_ship;  // eligible local ship for this confirmed tick
  double linear_time;
  Spot camera[IDS];
  int camera_set[IDS];
  Spot ship[IDS];       // the ship where it set the camera (Myship::update_position)
  int ship_set[IDS];
  Entry table[TABLE_SIZE];
};

Step steps[2];          // the last two steps, by frame parity
Spot live_camera[IDS];
Spot live_ship[IDS];
int live_camera_frame[IDS];

double tick_time=0;     // when the last step should have happened, seconds
double last_frame=0;    // when the last frame started drawing
double refresh_gap=1.0/60;
int frames_after_step=0,frames_between=0;  // for the log
unsigned midpoint_frames=0,midpoint_between=0;

// The frame being drawn
double alpha=1;
// Opt-in frame diagnostics, separate from the rolling FPS HUD counters.
bool frame_trace=false;
bool camera_trace=false;
unsigned long frame_trace_seq=0;
unsigned frame_trace_ticks=0;
double frame_trace_step=0,frame_trace_prev=0,frame_trace_interval=0;
double frame_trace_convert=0,frame_trace_present=0;
// Active, input-based prediction remains a desktop opt-in.
#ifdef __EMSCRIPTEN__
constexpr bool validated_prediction=false;
#else
constexpr bool validated_prediction=true;
#endif
bool prediction_requested=false;
bool linear_prediction=false;
int forecast_heading=-1;
bool prediction_stats=false;
// Diagnostic sample survives frame end, but never a mission/restart boundary.
struct ForecastSample {
  int frame=-1,id=-1;
  Myship *ship=nullptr;
  Spot endpoint{},camera{};
  int heading=0;
  double fraction=0;
};
ForecastSample forecast_sample;
unsigned forecast_count=0;
double forecast_sum=0,forecast_max=0;
int blend=0;            // steps[prev] holds the step before the current one
int cur_step=0,prev_step=1;
Spot cam={0,0};         // the same, 16.16
int sim_cam_x=0,sim_cam_y=0;  // the simulation's camera (World::get_x), which View::run draws at
Visible *ship_v=NULL;   // the followed ship, drawn at ship_fine (with the camera's blend)
Spot ship_fine={0,0};

// Frame-owned transforms, prepared once before any draw call.
struct VisualEntry { Visible *v; int px,py; };
VisualEntry visual[TABLE_SIZE];
struct PlaneTransform { int origin[2]; int fx,fy; long long fx16,fy16; long long cam16x,cam16y; };
PlaneTransform planes[9];
void prepare_object(Visible *v);

double now_seconds(void)
{
  return (double)SDL_GetPerformanceCounter()/(double)SDL_GetPerformanceFrequency();
}

double tick_seconds(void)
{
  int frequency=Eem::get_frequency();
  if (frequency<=0)
    frequency=30;
  return (1000/frequency)/1000.0;  // the timer runs at whole milliseconds (Eem::init)
}

unsigned slot_of(Visible *v)
{
  uintptr_t a=(uintptr_t)v;
  return (unsigned)((a>>4)^(a>>13))&(TABLE_SIZE-1);
}

void clear_step(Step &s)
{
  s.frame=-1;
  s.linear_ship=nullptr;
  for (int i=0;i<IDS;i++)
    s.camera_set[i]=s.ship_set[i]=0;
  for (int i=0;i<TABLE_SIZE;i++)
    s.table[i].v=NULL;
}

Step *filling=NULL;

void note_object(Visible *v)
{
  unsigned i=slot_of(v);
  for (int n=0;n<TABLE_SIZE;n++,i=(i+1)&(TABLE_SIZE-1))
  {
    Entry &e=filling->table[i];
    if (e.v==v)
      return;  // already noted (an object can be in more than one plane)
    if (e.v==NULL)
    {
      e.v=v;
      e.type=&typeid(*v);
      e.p.x=v->get_fine_x();
      e.p.y=v->get_fine_y();
      return;
    }
  }
}

const Entry *find_object(const Step &s,Visible *v)
{
  unsigned i=slot_of(v);
  for (int n=0;n<TABLE_SIZE;n++,i=(i+1)&(TABLE_SIZE-1))
  {
    const Entry &e=s.table[i];
    if (e.v==v)
      return &e;
    if (e.v==NULL)
      return NULL;
  }
  return NULL;
}

long long floor_div(long long a,long long b)
{
  long long q=a/b;
  if ((a%b!=0)&&((a<0)!=(b<0)))
    q--;
  return q;
}

int scale(void)  // pixels of the picture per unit: 2 at 640x400, 2K at K times that
{
  return Screen::convert(1,Spr::hires);
}

int to_pixels(long long fine)  // 16.16 units to whole pixels of the picture (floor)
{
  return (int)floor_div(fine*scale(),ONE);
}

int to_pixels_up(long long fine)  // the same, rounded up
{
  return -(int)floor_div(-fine*scale(),ONE);
}

int ifloor_d(double v) {return Smooth::ifloor(v);}
int iceil_d(double v) {return -Smooth::ifloor(-v);}

// Where an object at p (16.16) shows, in pixels from the picture's top left, for the drawing
// camera cam. Every world object and the level planes with a multiplier of 1 use this one formula
// (an object at a whole unit then sits exactly on the ground): floor((p - cam) * scale). A
// standing object can instead keep to the ground's grid (floor(p*scale) - ceil(cam*scale)), so a
// fraction left in its position doesn't make it shimmer against the ground while the view scrolls.
int screen_pixels(long long p,long long c,int standing)
{
  if (standing)
    return to_pixels(p)-to_pixels_up(c);
  return to_pixels(p-c);
}

long long blended(long long prev,long long cur,long long max_step)
{
  long long d=cur-prev;
  if (d>max_step||d<-max_step)
    return cur;
  return prev+(long long)Smooth::ifloor((double)d*alpha+0.5);
}

int is_screen_space(Visible *v)
{
  // Drawn at screen coordinates, not at the camera; the ones with a parallax shift themselves.
  return dynamic_cast<Background*>(v)||dynamic_cast<Fog*>(v)||dynamic_cast<Cloud*>(v)||
         dynamic_cast<Rain*>(v)||dynamic_cast<Snow*>(v)||dynamic_cast<Night*>(v)||
         dynamic_cast<DispInfo*>(v)||dynamic_cast<Countdown*>(v);
}

}  // namespace

void Smooth::init(void)
{
  static int done=0;
  if (done)
    return;
  done=1;
  int req=(int)Registry::get_int("Mods","smooth",FRAMES);
  Registry::set_int("Mods","smooth",(unsigned)req);
  req=(int)Cmd_line::get_int("smooth",req);
  if (req<OFF) req=OFF;
  if (req>FRAMES) req=FRAMES;
  smooth_mode=req;
  SDL_DisplayMode m;
  if ((SDL_GetCurrentDisplayMode(0,&m)==0)&&(m.refresh_rate>0))
    refresh_gap=1.0/m.refresh_rate;
  SYSINFO("mods: smooth scrolling %s (display %.0f Hz)",
          (req==FRAMES)?"with in-between frames":(req==FINE)?"fine positions only":"off",
          1.0/refresh_gap);
}

void Smooth::mission_end(void)
{
  if(prediction_stats && forecast_count)
    MESSAGE("prediction endpoint L1 ship error: mean %.3f max %.3f (%u samples)",
            forecast_sum/forecast_count,forecast_max,forecast_count);
  if (frames_after_step||frames_between)
    MESSAGE("mods: smooth scrolling drew %d frames after a step and %d in between",
            frames_after_step,frames_between);
  if(midpoint_frames)
    MESSAGE("deterministic replay midpoint frames=%u between=%u",midpoint_frames,midpoint_between);
  midpoint_frames=midpoint_between=0;
  frames_after_step=frames_between=0;
  restart_visual();
  prediction_requested=false;
  linear_prediction=false;
  prediction_stats=false;
  frame_trace=false;
  in_main_loop=0;
}

void Smooth::restart_visual(void)
{
  clear_step(steps[0]);
  clear_step(steps[1]);
  for(int i=0;i<IDS;++i) live_camera_frame[i]=-1;
  for(auto& entry:visual) entry.v=nullptr;
  filling=nullptr;
  forecast_sample=ForecastSample{};
  end_frame();
  tick_time=0;
}

void Smooth::mission_start(void)
{
  midpoint_frames=midpoint_between=0;
  init();
  frame_trace=Cmd_line::get_int("frame_trace",0)!=0;
  camera_trace=Cmd_line::get_int("camera_trace",0)==1 && !Comm::headless;
  frame_trace_seq=frame_trace_ticks=0;
  frame_trace_step=frame_trace_prev=frame_trace_interval=0;
  const auto prediction=RendererConfig::prediction(Cmd_line::get_int("presentation",0),
    smooth_mode,validated_prediction,Comm::headless);
  linear_prediction=prediction==RendererConfig::Prediction::linear;
  prediction_requested=linear_prediction || prediction==RendererConfig::Prediction::enabled;
  if(linear_prediction)
    MESSAGE("prediction enabled: linear extrapolation");
  else if(prediction_requested) {
#ifdef FF_PREDICTION_VALIDATION
    MESSAGE("prediction enabled: experimental desktop validation mode");
#else
    MESSAGE("prediction enabled: experimental desktop opt-in");
#endif
  }
  else if(prediction==RendererConfig::Prediction::pending_validation)
    MESSAGE("prediction requested: validation pending; using interpolation");
  else if(prediction==RendererConfig::Prediction::incompatible)
    MESSAGE("prediction requested: requires smooth=2 and graphical output; using existing smooth mode");
  prediction_stats=prediction_requested && Cmd_line::get_int("prediction_stats",0)!=0;
  forecast_count=0; forecast_sum=forecast_max=0;
  restart_visual();
  in_main_loop=0;
}

void Smooth::set_camera(int id,long long fx,long long fy,long long sx,long long sy)
{
  if (smooth_mode==OFF||id<0||id>=IDS)
    return;
  live_camera[id].x=fx;
  live_camera[id].y=fy;
  live_ship[id].x=sx;
  live_ship[id].y=sy;
  live_camera_frame[id]=KbdStat::local_frame();
}

void Smooth::tick_done(void)
{
  if (smooth_mode==OFF)
    return;
  int frame=KbdStat::local_frame();
  Step &s=steps[frame&1];
  clear_step(s);
  s.frame=frame;
  FOR_ALL_USERS(ID)
  {
    if (ID<0||ID>=IDS)
      continue;
    long long sx=(long long)world->get_x(ID)*ONE;
    long long sy=(long long)world->get_y(ID)*ONE;
    Spot c={sx,sy};
    // The ship's camera, if it set one this step and it rounds to the simulation's camera
    if (live_camera_frame[ID]==frame)
    {
      long long dx=floor_div(live_camera[ID].x,ONE)-world->get_x(ID);
      long long dy=floor_div(live_camera[ID].y,ONE)-world->get_y(ID);
      if (dx>=-2&&dx<=2&&dy>=-2&&dy<=2)
      {
        c=live_camera[ID];
        s.ship[ID]=live_ship[ID];
        s.ship_set[ID]=1;
      }
    }
    s.camera[ID]=c;
    s.camera_set[ID]=1;
  }
  if(linear_prediction && !Game::get_paused() && !Menu::in_use() && SDL_GetKeyboardFocus() &&
     !Fade::in_use() && !gamemanager->get_restart()) {
    const int id=NoNet::get_this_id();
    Myship *ship=id>=0 && id<IDS && s.ship_set[id] ? NoNet::get_ship(id) : nullptr;
    if(ship && ship->can_predict_visual() && !Fade::in_use(id)) {
      s.linear_ship=ship;
      s.linear_time=now_seconds();
    }
  }
  if(prediction_stats && forecast_sample.frame>=0 && frame!=forecast_sample.frame) {
    const auto sample=forecast_sample;
    forecast_sample=ForecastSample{};
    const int id=sample.id;
    if(frame==sample.frame+1 && id>=0 && id<IDS && s.ship_set[id] &&
       s.camera_set[id] && NoNet::get_ship(id)==sample.ship &&
       !Game::get_paused() && !Menu::in_use() && SDL_GetKeyboardFocus()!=NULL &&
       !Fade::in_use() && !Fade::in_use(id) && !gamemanager->get_restart()) {
      const Step &previous=steps[(frame&1)^1];
      if(previous.frame==sample.frame && previous.ship_set[id] && previous.camera_set[id]) {
        const long long delta[]={s.ship[id].x-previous.ship[id].x,s.ship[id].y-previous.ship[id].y,
          s.camera[id].x-previous.camera[id].x,s.camera[id].y-previous.camera[id].y};
        bool jump=false;
        for(long long d:delta) if(d>MAX_CAMERA_STEP||d<-MAX_CAMERA_STEP) jump=true;
        if(!jump) {
          const double dx=(double(s.ship[id].x)-double(sample.endpoint.x))/ONE;
          const double dy=(double(s.ship[id].y)-double(sample.endpoint.y))/ONE;
          const double cx=(double(s.camera[id].x)-double(sample.camera.x))/ONE;
          const double cy=(double(s.camera[id].y)-double(sample.camera.y))/ONE;
          const double error=std::abs(dx)+std::abs(dy);
          const int angle_error=Turn::sub_angle(sample.heading,sample.ship->get_angle());
          ++forecast_count; forecast_sum+=error;
          forecast_max=std::max(forecast_max,error);
          MESSAGE("PREDICTTRACE %d %d %.6f %.6f %.6f %.6f %.6f %d",
                  sample.frame,frame,sample.fraction,dx,dy,cx,cy,angle_error);
        }
      }
    }
  }
  filling=&s;
  View::for_each(note_object);
  filling=NULL;

  double now=now_seconds();
  double period=tick_seconds();
  double t=tick_time+period;
  if (t<now-period) t=now-period;
  if (t>now) t=now;
  tick_time=t;
}

int Smooth::frame_due(void)
{
  if (!in_main_loop||smooth_mode<FRAMES||Eem::untimed||Comm::headless)
    return 0;
  Comm::process_messages();  // input, and the timer's step if it is due
  if (Eem::queued())
    return 0;  // a step or input is waiting: read it first
  unsigned to_tick=Timer::ms_to_next();
  if (to_tick<2)
    return 0;
  // At most one frame a display refresh. With vsync the last present has already waited for it;
  // without vsync (or if it fails) this keeps the loop from drawing as fast as it can.
#ifdef FF_BROWSER
  // The browser: the page's animation frame (browser_next_frame in present) sets the pace at the
  // display's rate; SDL reports no refresh rate there, so a 1/60 s wait here capped it at ~60.
  double wait=0;
#else
  double wait=refresh_gap*0.85-(now_seconds()-last_frame);
#endif
  if (wait>0)
  {
    unsigned ms=(unsigned)(wait*1000)+1;
    if (ms+2>=to_tick)
      return 0;  // the step comes first
    SDL_Delay(ms);
  }
  return 1;
}

void Smooth::begin_frame(int after_step)
{
  if (after_step) frames_after_step++; else frames_between++;
  last_frame=now_seconds();
  if(frame_trace) {
    frame_trace_interval=frame_trace_seq?last_frame-frame_trace_prev:0;
    frame_trace_prev=last_frame;
    frame_trace_convert=Video::t_convert;
    frame_trace_present=Video::t_present;
  }
  // Every frame starts without a forecast; ineligible or discontinuous
  // frames retain only the normal confirmed/interpolated positions.
  end_frame();
  // Keep the most recent eligible sample until the next simulation tick.
  // A later render with no time left for a forecast must not erase it.
  if (smooth_mode==OFF) {
    forecast_sample=ForecastSample{};
    return;
  }
  int frame=KbdStat::local_frame();
  if(linear_prediction && (Game::get_paused() || Menu::in_use() || !SDL_GetKeyboardFocus())) {
    steps[0].linear_ship=nullptr;
    steps[1].linear_ship=nullptr;
  }
  if (forecast_sample.frame>=0 &&
      (forecast_sample.frame!=frame ||
       Game::get_paused() || Menu::in_use() || !SDL_GetKeyboardFocus() ||
       Fade::in_use() || gamemanager->get_restart()))
    forecast_sample=ForecastSample{};
  cur_step=frame&1;
  prev_step=cur_step^1;
  if (steps[cur_step].frame!=frame)
    return;  // the step wasn't noted (a step outside Game::main_loop): draw as before
  frame_active=1;
  // Explicit deterministic visual replay probe: sample the midpoint of
  // consecutive recorded ticks, without scheduling extra simulation steps.
  // Never enable this in ordinary timed or headless gameplay.
  static const bool midpoint_probe=
    Cmd_line::get_int("replay_visual_clock",0)!=0 &&
    Cmd_line::get_int("replay_interpolation_probe",0)!=0 &&
    Cmd_line::get_int("fast",0)!=0 && Cmd_line::get_int("sos_none",0)!=0;
  const bool probe=midpoint_probe && Eem::untimed && !Comm::headless;
  blend=(smooth_mode==FRAMES)&&(!Eem::untimed||probe)&&!Comm::headless&&
    (steps[prev_step].frame==frame-1);
  if (blend)
  {
    alpha=probe?(after_step?0.25:0.75):(now_seconds()-tick_time)/tick_seconds();
    if(probe) {
      if(!midpoint_frames)
        MESSAGE("deterministic replay interpolation midpoint active");
      ++midpoint_frames;
      if(!after_step) ++midpoint_between;
    }
    if (alpha<0) alpha=0;
    if (alpha>1) alpha=1;
  }
  int id=world->get_current_displayed();
  if (forecast_sample.frame>=0 &&
      (id<0 || id>=IDS || id!=forecast_sample.id ||
       NoNet::get_ship(id)!=forecast_sample.ship || Fade::in_use(id)))
    forecast_sample=ForecastSample{};
  sim_cam_x=world->get_x();
  sim_cam_y=world->get_y();
  Spot c={(long long)sim_cam_x*ONE,(long long)sim_cam_y*ONE};
  ship_v=NULL;
  if ((id>=0)&&(id<IDS)&&steps[cur_step].camera_set[id])
  {
    const Step &n=steps[cur_step],&o=steps[prev_step];
    c=n.camera[id];
    int has_ship=n.ship_set[id];
    Spot sh=n.ship[id];
    if (blend&&o.camera_set[id]&&(!has_ship||o.ship_set[id]))
    {
      // The camera and the ship blend together or not at all (a jump of either: teleport,
      // respawn, ScrCatch::reset), so the ship keeps its place on the screen.
      long long d[4]={n.camera[id].x-o.camera[id].x,n.camera[id].y-o.camera[id].y,
                      has_ship?n.ship[id].x-o.ship[id].x:0,has_ship?n.ship[id].y-o.ship[id].y:0};
      int jump=0;
      for (int i=0;i<4;i++)
        if (d[i]>MAX_CAMERA_STEP||d[i]<-MAX_CAMERA_STEP)
          jump=1;
      if (!jump)
      {
        c.x=blended(o.camera[id].x,c.x,MAX_CAMERA_STEP);
        c.y=blended(o.camera[id].y,c.y,MAX_CAMERA_STEP);
        if (has_ship)
        {
          sh.x=blended(o.ship[id].x,sh.x,MAX_CAMERA_STEP);
          sh.y=blended(o.ship[id].y,sh.y,MAX_CAMERA_STEP);
        }
      }
    }
    if (has_ship)
    {
      Myship *ship=NoNet::get_ship(id);
      ship_v=ship?(Visible*)ship:NULL;
      ship_fine=sh;
      if(prediction_requested && ship) {
        ff_render::PredictionEligibility policy;
        policy.requested=prediction_requested;
        policy.timed=blend && !Eem::untimed && !Comm::headless;
        policy.consecutive=o.frame==frame-1 && o.camera_set[id] && o.ship_set[id];
        policy.local_ship=id==NoNet::get_this_id();
        policy.focused=SDL_GetKeyboardFocus()!=NULL;
        policy.demo=KbdStat::is_demo();
        policy.network=NoNet::is_network_mode();
        policy.paused=Game::get_paused()!=0;
        policy.menu=Menu::in_use()!=0;
        policy.transitioning=Fade::in_use()!=0 || Fade::in_use(id)!=0 || gamemanager->get_restart()!=0;
        policy.elapsed=last_frame-tick_time;
        policy.tick_duration=tick_seconds();
        // A hidden window can resume without drawing an unfocused frame.
        policy.supported_motion=linear_prediction
          ? n.linear_ship==ship && o.linear_ship==ship && ship->can_predict_visual() &&
            last_frame-o.linear_time<=2*policy.tick_duration
          : ff_render::prediction_input_supported(
              SysSet::get(SysSet::INPUT_DEVICE),KbdStat::prediction_input_ignored(),NetMsg::in_use()!=0);
        if(ff_render::prediction_allowed(policy)) {
          Spot target, camera;
          int heading=ship->get_angle();
          bool predicted=true;
          if(linear_prediction) {
            using ff_render::linear_prediction_endpoint;
            target={linear_prediction_endpoint(o.ship[id].x,n.ship[id].x),
                    linear_prediction_endpoint(o.ship[id].y,n.ship[id].y)};
            camera={linear_prediction_endpoint(o.camera[id].x,n.camera[id].x),
                    linear_prediction_endpoint(o.camera[id].y,n.camera[id].y)};
          } else {
            predicted=Cmd_line::get_int("prediction_state_check",0)==1
              ? Game::checked_prediction(*ship,target.x,target.y,camera.x,camera.y,heading)
              : ship->predict_visual(target.x,target.y,camera.x,camera.y,heading);
          }
          if(predicted) {
            // Reject discontinuities in both the confirmed and forecast endpoints.
            const long long delta[]={
              n.ship[id].x-o.ship[id].x,n.ship[id].y-o.ship[id].y,
              n.camera[id].x-o.camera[id].x,n.camera[id].y-o.camera[id].y,
              target.x-n.ship[id].x,target.y-n.ship[id].y,
              camera.x-n.camera[id].x,camera.y-n.camera[id].y};
            bool jump=false;
            for(long long d:delta) if(d>MAX_CAMERA_STEP||d<-MAX_CAMERA_STEP) jump=true;
            if(jump)
              forecast_sample=ForecastSample{};
            if(!jump) {
              const double f=ff_render::prediction_fraction(policy.elapsed,policy.tick_duration);
              const auto x=ff_render::prediction_axis(n.ship[id].x,n.camera[id].x,target.x,camera.x,f);
              const auto y=ff_render::prediction_axis(n.ship[id].y,n.camera[id].y,target.y,camera.y,f);
              ship_fine={x.ship,y.ship};
              c={x.camera,y.camera};
              if(!linear_prediction)
                forecast_heading=ff_render::prediction_heading(ship->get_angle(),heading,Mp::TURNQUALITY,f);
              if(prediction_stats)
                forecast_sample=ForecastSample{frame,id,ship,target,camera,heading,f};
            }
          }
        }
      }
    }
  }
  cam=c;
  for (int i=0;i<TABLE_SIZE;i++) visual[i].v=NULL;
  View::for_each(prepare_object);
  Level &level=world->get_level();
  for (int i=1;i<9;i++) {
    const auto& plane=level.plane[gamemanager->get_sublevel()][i];
    auto& p=planes[i];
    plane_origin(plane.mulx,plane.muly,p.origin,p.fx,p.fy);
    // Keep the legacy gather origin, but retain the exact residual relative
    // to that origin. Quantize once to signed 16.16 picture pixels.
    const int s=scale();
    p.fx16=ff_render::terrain_origin_fixed(cam.x,s,plane.mulx,p.origin[0]);
    p.fy16=ff_render::terrain_origin_fixed(cam.y,s,plane.muly,p.origin[1]);
    // Ground lock: the same exact camera the terrain origin was made from, in 16.16 picture px.
    p.cam16x=static_cast<long long>(ff_render::exact_plane_camera(cam.x,s,plane.mulx)*65536.0);
    p.cam16y=static_cast<long long>(ff_render::exact_plane_camera(cam.y,s,plane.muly)*65536.0);
  }
}

int Smooth::ship_phase(Visible *ship,int original,int first,int dirs)
{
  if(!frame_active || ship!=ship_v || forecast_heading<0 || dirs<=0) return original;
  return ff_render::prediction_sprite_phase(forecast_heading,first,dirs,Mp::TURNQUALITY);
}

double Smooth::weather_fraction(void)
{
  return frame_active&&blend?alpha:1.0;
}

void Smooth::end_frame(void)
{
  frame_active=0;
  forecast_heading=-1;
  ship_v=nullptr;
  ship_fine={0,0};
  cam={0,0};
  blend=0;
  alpha=1;
}

// The shift (in pixels) that puts what v draws at its whole-unit position (ax, ay) where the
// position model wants it (screen_pixels); View::run's origin is the simulation's camera.
static void resolve_object_position(Visible *v,long long &x,long long &y,int &standing)
{
  x=v->get_fine_x();
  y=v->get_fine_y();
  standing=0;
  if (v==ship_v)
  {
    x=ship_fine.x;
    y=ship_fine.y;
  }
  else
  {
    const Entry *e=find_object(steps[prev_step],v);
    if (e&&((e->type!=&typeid(*v))||(steps[prev_step].frame!=steps[cur_step].frame-1)))
      e=NULL;
    if (e&&(e->p.x==x)&&(e->p.y==y))
      standing=1;
    else if (e&&blend)
    {
      x=blended(e->p.x,x,MAX_OBJECT_STEP);
      y=blended(e->p.y,y,MAX_OBJECT_STEP);
    }
  }
}

bool Smooth::visual_position(Visible *v,long long &x,long long &y,
                             long long &cx,long long &cy)
{
  if (!frame_active||!v||is_screen_space(v))
    return false;
  int standing;
  resolve_object_position(v,x,y,standing);
  cx=cam.x;
  cy=cam.y;
  return true;
}

static void calculate_object_shift(Visible *v,int ax,int ay,int &fx,int &fy)
{
  long long x,y;
  int standing;
  resolve_object_position(v,x,y,standing);
  int s=scale();
  fx=screen_pixels(x,cam.x,standing)-s*(ax-sim_cam_x);
  fy=screen_pixels(y,cam.y,standing)-s*(ay-sim_cam_y);
}

namespace {
void prepare_object(Visible *v)
{
  unsigned i=slot_of(v);
  for (int n=0;n<TABLE_SIZE;n++,i=(i+1)&(TABLE_SIZE-1))
  {
    VisualEntry &e=visual[i];
    if (e.v==v) return;
    if (!e.v)
    {
      calculate_object_shift(v,0,0,e.px,e.py);
      e.v=v;
      return;
    }
  }
}
}

static void object_shift(Visible *v,int ax,int ay,int &fx,int &fy)
{
  unsigned i=slot_of(v);
  for (int n=0;n<TABLE_SIZE;n++,i=(i+1)&(TABLE_SIZE-1))
  {
    const VisualEntry &e=visual[i];
    if (e.v==v)
    {
      fx=e.px-scale()*ax;
      fy=e.py-scale()*ay;
      return;
    }
    if (!e.v) break;
  }
  // Radar targets can be outside the view list. Retain the same visual model.
  calculate_object_shift(v,ax,ay,fx,fy);
}

void Smooth::view_object(Screen& screen,Visible *v,int plane,int refx,int refy)
{
  if (!frame_active)
    return;
  if ((plane>=9)||is_screen_space(v))  // plane 9: the radar, the mouse spot and the panel
  {
    screen.clear_fine();
    return;
  }
  int fx,fy;
  const int ax=v->get_x(),ay=v->get_y();
  object_shift(v,ax,ay,fx,fy);
  // Preserve the original integer shift for all legacy paths. The exact
  // shift is relative to the same simulation camera and object anchor.
  long long x,y,cx,cy;
  const bool native=ff_render::ScopedRenderTarget::nativeOwns(screen.render_view()) || ff_render::ScopedRenderTarget::nativeCpuOwns(screen.render_view());
  if(native && visual_position(v,x,y,cx,cy)) {
    const int s=scale();
    screen.set_fine_exact(refx,refy,fx,fy,
      ff_render::object_origin_fixed(x,cx,s,ax,sim_cam_x),
      ff_render::object_origin_fixed(y,cy,s,ay,sim_cam_y));
    screen.set_snap_camera(cx*s,cy*s);  // ground lock: objects round like the ground
  } else screen.set_fine(refx,refy,fx,fy);
  // Log the actual world-object shift, never a radar or HUD projection.
  if(camera_trace && v==ship_v) {
    const int s=scale();
    const long long rx=ship_fine.x-cam.x,ry=ship_fine.y-cam.y;
    const long long px=(static_cast<long long>(ax)-sim_cam_x)*s+fx;
    const long long py=(static_cast<long long>(ay)-sim_cam_y)*s+fy;
    MESSAGE("CAMERATRACE tick=%d alpha=%.6f native=%d scale=%d relative16=%lld,%lld legacy=%lld,%lld",
      KbdStat::local_frame(),alpha,int(native),s,rx,ry,px,py);
  }
}

void Smooth::fine_at(Screen& screen,Visible *v,int ax,int ay)
{
  if (!frame_active||!v)
    return;
  int fx,fy;
  object_shift(v,ax,ay,fx,fy);
  // Native targets: the same exact shift and ground-lock rounding as view_object, so the radar
  // follows its ship or target in whole physical pixels like everything else.
  long long x,y,cx,cy;
  const bool native=ff_render::ScopedRenderTarget::nativeOwns(screen.render_view()) || ff_render::ScopedRenderTarget::nativeCpuOwns(screen.render_view());
  if(native && visual_position(v,x,y,cx,cy)) {
    const int s=scale();
    screen.set_fine_exact(screen.ox,screen.oy,fx,fy,
      ff_render::object_origin_fixed(x,cx,s,ax,sim_cam_x),
      ff_render::object_origin_fixed(y,cy,s,ay,sim_cam_y));
    screen.set_snap_camera(cx*s,cy*s);
  } else screen.set_fine(screen.ox,screen.oy,fx,fy);
}

Visible *Smooth::followed_ship(void)
{
  return frame_active?ship_v:NULL;
}

// Plane units for the top left corner and the shift in pixels, for a plane with the multiplier
// (mulx, muly): the tiles (whole units) then show at floor((t - mul*cam) * scale), which at a
// multiplier of 1 is exactly where screen_pixels puts objects.
static int plane_pixels(float mul,long long c)
{
  if (mul==1.0f)
    return to_pixels_up(c);
  return ff_render::plane_camera_pixels(c,scale(),mul);
}

void Smooth::plane_origin(float mulx,float muly,int *lmin,int &fx,int &fy)
{
  int s=scale();
  int px=plane_pixels(mulx,cam.x);
  int py=plane_pixels(muly,cam.y);
  lmin[0]=(int)floor_div(px,s);
  lmin[1]=(int)floor_div(py,s);
  fx=s*lmin[0]-px;
  fy=s*lmin[1]-py;
}

void Smooth::prepared_plane(int plane,int *lmin,int &fx,int &fy)
{
  const PlaneTransform &p=planes[plane];
  lmin[0]=p.origin[0]; lmin[1]=p.origin[1];
  fx=p.fx; fy=p.fy;
}

bool Smooth::prepared_plane_exact(int plane,long long &fx16,long long &fy16)
{
  if(!frame_active||plane<1||plane>=9) return false;
  fx16=planes[plane].fx16; fy16=planes[plane].fy16;
  return true;
}

bool Smooth::plane_camera16(int plane,long long &x16,long long &y16)
{
  if(!frame_active||plane<1||plane>=9) return false;
  x16=planes[plane].cam16x; y16=planes[plane].cam16y;
  return true;
}

int Smooth::parallax_fine(double mul,int w,int vertical)
{
  if (!frame_active)
    return 0;
  return -(plane_pixels((float)mul,vertical?cam.y:cam.x)-scale()*w);
}

double Smooth::parallax_delta(double mul,int w,int vertical)
{
  if (!frame_active)
    return 0;
  const double c=double(vertical?cam.y:cam.x)/ONE;
  return mul*c-w;
}

int Smooth::pixels_per_unit(void)
{
  return scale();
}

// Mods: fps. The ` key (grave, left of 1) toggles the frame counter (as Ctrl+Alt+F does); `[Mods] fps` = 1 (or the engine
// switch fps=1) starts with it on. It also counts simulation steps a second. Drawing only: it
// reads nothing the simulation uses.
static int fps_ticks=0, fps_shown=0, fps_f12_down=0, fps_init=0;
static unsigned fps_tick_time=0;

void Smooth::fps_note_tick(void)
{
  fps_ticks++;
  unsigned now=SDL_GetTicks();
  if (now-fps_tick_time>=1000)
  {
    fps_shown=(int)(fps_ticks*1000.0/(now-fps_tick_time)+0.5);
    fps_ticks=0;
    fps_tick_time=now;
  }
}

int Smooth::fps_steps(void)
{
  return fps_shown;
}

int Smooth::fps_poll_key(void)
{
  if (Comm::headless)
    return 0;
  int toggle=0;
  if (!fps_init)
  {
    fps_init=1;
    int on=(int)Registry::get_int("Mods","fps",0);
    Registry::set_int("Mods","fps",(unsigned)on);
    toggle=(int)Cmd_line::get_int("fps",on)?1:0;
  }
  int down=SDL_GetKeyboardState(NULL)[SDL_SCANCODE_GRAVE]?1:0;
  if (down&&!fps_f12_down)
    toggle=1;
  fps_f12_down=down;
  return toggle;
}

// Mods: fps. Where a frame goes, averaged over a second: display_service (drawing into the
// framebuffer), the palette conversion and texture upload, and render + present (which also waits
// for vsync). Timing only; nothing the simulation reads.
static double tm_draw=0, tm_n=0, tm_t0=0, tm_step=0, tm_steps=0;
static char tm_text[64]="";

void Smooth::fps_step(double seconds)
{
  tm_step+=seconds;
  tm_steps++;
  if(frame_trace) {frame_trace_step+=seconds; ++frame_trace_ticks;}
}

void Smooth::fps_frame(double draw_seconds)
{
  tm_draw+=draw_seconds;
  tm_n++;
  double now=now_seconds();
  // Inspect frame-owned prediction before end_frame clears it. Diagnostic
  // endpoint samples intentionally have a different lifetime.
  if(prediction_requested && Cmd_line::get_int("prediction_reset_trace",0)==1) {
    MESSAGE("PREDRESETTRACE tick=%d paused=%d menu=%d focused=%d forecast=%d",
      KbdStat::local_frame(),int(Game::get_paused()!=0),int(Menu::in_use()!=0),
      int(SDL_GetKeyboardFocus()!=NULL),int(forecast_heading>=0));
  }
  if(frame_trace) {
    // render_frame calls this after copy2vga and before end_frame resets alpha.
    MESSAGE("FRAMETRACE %lu %d %u %.6f %.3f %.3f %.3f %.3f %.3f",
      ++frame_trace_seq,KbdStat::local_frame(),frame_trace_ticks,alpha,
      frame_trace_interval*1000,frame_trace_step*1000,draw_seconds*1000,
      (Video::t_convert-frame_trace_convert)*1000,
      (Video::t_present-frame_trace_present)*1000);
    frame_trace_ticks=0; frame_trace_step=0;
  }
  if (tm_t0==0) tm_t0=now;
  if (now-tm_t0>=1.0)
  {
    snprintf(tm_text,sizeof tm_text,"STEP %.1f DRAW %.1f CONV %.1f PRES %.1f MS",
             tm_steps>0 ?tm_step*1000/tm_steps :0.0,tm_draw*1000/tm_n,Video::t_convert*1000/tm_n,Video::t_present*1000/tm_n);
    tm_draw=tm_n=tm_step=tm_steps=0;
    Video::t_convert=Video::t_present=0;
    tm_t0=now;
  }
}

const char *Smooth::fps_timing(void)
{
  return tm_text;
}

double Smooth::now(void)
{
  return now_seconds();
}
