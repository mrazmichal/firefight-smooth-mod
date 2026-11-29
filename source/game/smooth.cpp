// Mods: smooth scrolling (smooth.h). Code written for the port, 0BSD (LICENSE).
// MSVC needs the CRT math declarations before the legacy headers define _INC_MATH.
#ifdef _MSC_VER
#include <math.h>
#endif
#include "headers.h"
#include <SDL.h>
#include <typeinfo>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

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

// The frame being drawn
double alpha=1;
int presentation=0;
int forecast_heading=-1, forecast_frame=-1;
Spot forecast_endpoint={0,0}, forecast_camera={0,0};
Spot forecast_b_ship={0,0}, forecast_b_camera={0,0};
Spot forecast_origin={0,0}, forecast_camera_origin={0,0};
int forecast_end_angle=0, forecast_b_valid=0;
double forecast_alpha=0;
unsigned telemetry_mission=0, telemetry_discarded=0;
int telemetry_enabled=0;

// Each row represents the last displayed forecast for one authoritative tick.
// Native: machine-readable stderr; browser: direct synchronous JS callback.
void telemetry_row(int tick,Spot actual,Spot camera,int angle)
{
  const double dx=(double)(actual.x-forecast_endpoint.x)/ONE;
  const double dy=(double)(actual.y-forecast_endpoint.y)/ONE;
  const double cx=(double)(camera.x-forecast_camera.x)/ONE;
  const double cy=(double)(camera.y-forecast_camera.y)/ONE;
  const int da=Turn::sub_angle(forecast_end_angle,angle);
  const double deg=(double)da*360.0/Mp::TURNQUALITY;
  const double bx=(double)(actual.x-forecast_b_ship.x)/ONE;
  const double by=(double)(actual.y-forecast_b_ship.y)/ONE;
  const double bcx=(double)(camera.x-forecast_b_camera.x)/ONE;
  const double bcy=(double)(camera.y-forecast_b_camera.y)/ONE;
  const long long moves[]={actual.x-forecast_origin.x,actual.y-forecast_origin.y,
      camera.x-forecast_camera_origin.x,camera.y-forecast_camera_origin.y};
  int jump=0;
  for (int i=0;i<4;i++) if (moves[i]>MAX_CAMERA_STEP||moves[i]<-MAX_CAMERA_STEP) jump=1;
#ifdef __EMSCRIPTEN__
  EM_ASM({
    if (Module.ffPredictionSample) Module.ffPredictionSample(
      $0,$1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14);
  },telemetry_mission,tick,forecast_alpha,dx,dy,cx,cy,deg,forecast_b_valid,bx,by,bcx,bcy,jump,telemetry_discarded);
#else
  fprintf(stderr,"prediction_csv,%u,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%.6f,%.6f,%.6f,%.6f,%d,%u\n",
      telemetry_mission,tick,forecast_alpha,dx,dy,cx,cy,deg,forecast_b_valid,bx,by,bcx,bcy,jump,telemetry_discarded);
#endif
}
Visible *forecast_ship=NULL;
unsigned forecast_count=0;
unsigned prediction_frames=0, prediction_applied=0, prediction_focus=0, prediction_late=0, prediction_ship=0;
double prediction_report=0;
double forecast_sum=0,forecast_max=0;
int blend=0;            // steps[prev] holds the step before the current one
int cur_step=0,prev_step=1;
double cam_x=0,cam_y=0; // the drawing camera, units
Spot cam={0,0};         // the same, 16.16
int sim_cam_x=0,sim_cam_y=0;  // the simulation's camera (World::get_x), which View::run draws at
Visible *ship_v=NULL;   // the followed ship, drawn at ship_fine (with the camera's blend)
Spot ship_fine={0,0};

// Frame-owned transforms, prepared once before any draw call.
struct VisualEntry { Visible *v; int px,py; };
VisualEntry visual[TABLE_SIZE];
struct PlaneTransform { int origin[2]; int fx,fy; };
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
  return (presentation==1?cur:prev)+(long long)Smooth::ifloor((double)d*alpha+0.5);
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
  presentation=(int)Cmd_line::get_int("presentation",0);
  if (presentation<0||presentation>2) presentation=0;
  telemetry_enabled=(int)Cmd_line::get_int("prediction_stats",0);
  MESSAGE("mods: presentation mode %d",presentation);
  SDL_DisplayMode m;
  if ((SDL_GetCurrentDisplayMode(0,&m)==0)&&(m.refresh_rate>0))
    refresh_gap=1.0/m.refresh_rate;
  SYSINFO("mods: smooth scrolling %s (display %.0f Hz)",
          (req==FRAMES)?"with in-between frames":(req==FINE)?"fine positions only":"off",
          1.0/refresh_gap);
}

void Smooth::mission_end(void)
{
  if (forecast_count) MESSAGE("mods: prediction endpoint L1 error mean %.3f max %.3f units (%u samples)",forecast_sum/forecast_count,forecast_max,forecast_count);
  if (frames_after_step||frames_between)
    MESSAGE("mods: smooth scrolling drew %d frames after a step and %d in between",
            frames_after_step,frames_between);
  frames_after_step=frames_between=0;
  in_main_loop=0;
}

void Smooth::mission_start(void)
{
  init();
  clear_step(steps[0]);
  clear_step(steps[1]);
  for (int i=0;i<IDS;i++)
    live_camera_frame[i]=-1;
  tick_time=0;
  forecast_frame=-1; forecast_ship=NULL; forecast_heading=-1;
  forecast_count=0; forecast_sum=forecast_max=0;
  ++telemetry_mission; telemetry_discarded=0;
  prediction_frames=prediction_applied=prediction_focus=prediction_late=prediction_ship=0;
  prediction_report=now_seconds();
  frame_active=0;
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
  bool matched_forecast=false;
  if (forecast_frame==frame-1&&!NoNet::is_network_mode()&&!KbdStat::is_demo()&&!Game::get_paused()&&!Menu::in_use())
  {
    int id=NoNet::get_this_id();
    Myship *ship=NoNet::get_ship(id);
    if (id>=0&&id<IDS&&ship&&(Visible*)ship==forecast_ship&&s.ship_set[id])
    {
      double dx=(double)(s.ship[id].x-forecast_endpoint.x)/ONE;
      double dy=(double)(s.ship[id].y-forecast_endpoint.y)/ONE;
      double error=dx<0?-dx:dx; error+=dy<0?-dy:dy;
      forecast_sum+=error; if(error>forecast_max) forecast_max=error; ++forecast_count;
      matched_forecast=true;
      if (telemetry_enabled) telemetry_row(frame,s.ship[id],s.camera[id],ship->get_angle());
    }
  }
  if (forecast_frame>=0&&!matched_forecast) ++telemetry_discarded;
  forecast_frame=-1;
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
  double wait=refresh_gap*0.85-(now_seconds()-last_frame);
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
  if (presentation==2) ++prediction_frames;
  frame_active=0;
  blend=0;
  alpha=1;
  if (smooth_mode==OFF)
    return;
  int frame=KbdStat::local_frame();
  cur_step=frame&1;
  prev_step=cur_step^1;
  if (steps[cur_step].frame!=frame)
    return;  // the step wasn't noted (a step outside Game::main_loop): draw as before
  frame_active=1;
  blend=(smooth_mode==FRAMES)&&!Eem::untimed&&!Comm::headless&&(steps[prev_step].frame==frame-1);
  if (blend)
  {
    alpha=(now_seconds()-tick_time)/tick_seconds();
    if (alpha<0) alpha=0;
    if (alpha>1) alpha=1;
  }
  int id=world->get_current_displayed();
  sim_cam_x=world->get_x();
  sim_cam_y=world->get_y();
  Spot c={(long long)sim_cam_x*ONE,(long long)sim_cam_y*ONE};
  ship_v=NULL;
  forecast_heading=-1;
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
      if (presentation==2&&blend&&ship&&id==NoNet::get_this_id()&&
          !NoNet::is_network_mode()&&!KbdStat::is_demo()&&!Game::get_paused()&&
          !Menu::in_use()&&SDL_GetKeyboardFocus()&&now_seconds()-tick_time<=tick_seconds())
      {
        Spot target, camera; int heading;
        if (ship->predict_visual(target.x,target.y,camera.x,camera.y,heading))
        {
          sh=n.ship[id]; c=n.camera[id];
          sh.x+=(long long)((target.x-sh.x)*alpha); sh.y+=(long long)((target.y-sh.y)*alpha);
          c.x+=(long long)((camera.x-c.x)*alpha); c.y+=(long long)((camera.y-c.y)*alpha);
          ship_fine=sh;
          int delta=Turn::sub_angle(ship->get_angle(),heading);
          forecast_heading=(ship->get_angle()+(int)(delta*alpha)+Mp::TURNQUALITY)%Mp::TURNQUALITY;
          forecast_frame=frame; forecast_endpoint=target; forecast_ship=ship_v;
          forecast_camera=camera; forecast_end_angle=heading; forecast_alpha=alpha;
          forecast_origin=n.ship[id]; forecast_camera_origin=n.camera[id];
          forecast_b_valid=o.frame==frame-1&&o.ship_set[id]&&o.camera_set[id];
          if (forecast_b_valid)
          {
            forecast_b_ship.x=2*n.ship[id].x-o.ship[id].x;
            forecast_b_ship.y=2*n.ship[id].y-o.ship[id].y;
            forecast_b_camera.x=2*n.camera[id].x-o.camera[id].x;
            forecast_b_camera.y=2*n.camera[id].y-o.camera[id].y;
          }
          ++prediction_applied;
        }
      }
    }
  }
  if (presentation==2)
  {
    if (forecast_heading<0)
    {
      if (!SDL_GetKeyboardFocus()) ++prediction_focus;
      else if (now_seconds()-tick_time>tick_seconds()) ++prediction_late;
      else ++prediction_ship;
    }
    if (last_frame-prediction_report>=5.0)
    {
      MESSAGE("prediction C: applied %u/%u frames; fallback focus=%u late=%u other=%u; endpoint samples=%u",prediction_applied,prediction_frames,prediction_focus,prediction_late,prediction_ship,forecast_count);
      prediction_report=last_frame;
    }
  }
  cam=c;
  cam_x=(double)c.x/ONE;
  cam_y=(double)c.y/ONE;
  for (int i=0;i<TABLE_SIZE;i++) visual[i].v=NULL;
  View::for_each(prepare_object);
  Level &level=world->get_level();
  for (int i=1;i<9;i++)
    plane_origin(level.plane[gamemanager->get_sublevel()][i].mulx,
                 level.plane[gamemanager->get_sublevel()][i].muly,
                 planes[i].origin,planes[i].fx,planes[i].fy);
}

void Smooth::end_frame(void)
{
  frame_active=0;
}

// The shift (in pixels) that puts what v draws at its whole-unit position (ax, ay) where the
// position model wants it (screen_pixels); View::run's origin is the simulation's camera.
static void calculate_object_shift(Visible *v,int ax,int ay,int &fx,int &fy)
{
  long long x=v->get_fine_x();
  long long y=v->get_fine_y();
  int standing=0;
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
  object_shift(v,v->get_x(),v->get_y(),fx,fy);
  screen.set_fine(refx,refy,fx,fy);
}

void Smooth::fine_at(Screen& screen,Visible *v,int ax,int ay)
{
  if (!frame_active||!v)
    return;
  int fx,fy;
  object_shift(v,ax,ay,fx,fy);
  screen.set_fine(screen.ox,screen.oy,fx,fy);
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
  return iceil_d((double)scale()*(double)mul*((double)c/ONE));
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
  double c=vertical?cam_y:cam_x;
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
}

void Smooth::fps_frame(double draw_seconds)
{
  tm_draw+=draw_seconds;
  tm_n++;
  double now=now_seconds();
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

int Smooth::ship_phase(Visible *ship,int original,int first,int dirs)
{
  if (!frame_active||ship!=ship_v||forecast_heading<0||dirs<=0) return original;
  int a=(forecast_heading+Mp::TURNQUALITY/dirs/2)%Mp::TURNQUALITY;
  return first+((a*((dirs<<16)/Mp::TURNQUALITY))>>16);
}
