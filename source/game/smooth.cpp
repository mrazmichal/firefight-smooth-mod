// Mods: smooth scrolling (smooth.h). Code written for the port, 0BSD (LICENSE).
// MSVC needs the CRT math declarations before the legacy headers define _INC_MATH.
#ifdef _MSC_VER
#include <math.h>
#endif
#include <1sp_visual_phase.h>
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
// Opt-in diagnostics only. Independent of the rolling FPS HUD counters.
bool frame_trace=false;
// Activation remains closed until CPU-0/1 and native gameplay validation.
constexpr bool validated_prediction=false;
bool prediction_requested=false;
int forecast_heading=-1;
bool prediction_stats=false;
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
unsigned long frame_trace_seq=0;
unsigned frame_trace_ticks=0;
double frame_trace_step=0,frame_trace_prev=0,frame_trace_interval=0;
double frame_trace_convert=0,frame_trace_present=0;
int blend=0;            // steps[prev] holds the step before the current one
int cur_step=0,prev_step=1;
double cam_x=0,cam_y=0; // the drawing camera, units
bool cpu_subpixel=false;
Spot cam={0,0};         // the same, 16.16
int sim_cam_x=0,sim_cam_y=0;  // the simulation's camera (World::get_x), which View::run draws at
Visible *ship_v=NULL;   // the followed ship, drawn at ship_fine (with the camera's blend)
Spot ship_fine={0,0};

// Frame-owned transforms, prepared once before any draw call.
struct VisualEntry { Visible *v; int px,py; };
VisualEntry visual[TABLE_SIZE];
struct PlaneTransform { int origin[2]; int fx,fy; double sample_x,sample_y; };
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
  cpu_subpixel=Cmd_line::get_int("cpu_subpixel",0)!=0;
  if(cpu_subpixel) MESSAGE("mods: experimental CPU subpixel sprites enabled");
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
  forecast_sample=ForecastSample{};
  if (frames_after_step||frames_between)
    MESSAGE("mods: smooth scrolling drew %d frames after a step and %d in between",
            frames_after_step,frames_between);
  frames_after_step=frames_between=0;
  in_main_loop=0;
}

void Smooth::restart_visual(void)
{
  clear_step(steps[0]);
  clear_step(steps[1]);
  for(int i=0;i<IDS;++i) live_camera_frame[i]=-1;
  for(auto &entry:visual) entry.v=nullptr;
  filling=nullptr;
  ship_v=nullptr;
  forecast_sample=ForecastSample{};
  forecast_heading=-1;
  blend=0;
  alpha=1;
  tick_time=0;
  frame_active=0;
}

void Smooth::mission_start(void)
{
  init();
  frame_trace=Cmd_line::get_int("frame_trace",0)!=0;
  prediction_requested=validated_prediction && Cmd_line::get_int("presentation",0)==2;
  prediction_stats=prediction_requested && Cmd_line::get_int("prediction_stats",0)!=0;
  forecast_sample=ForecastSample{};
  forecast_count=0; forecast_sum=forecast_max=0;
  frame_trace_seq=frame_trace_ticks=0;
  frame_trace_step=frame_trace_prev=frame_trace_interval=0;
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
  if(prediction_stats && forecast_sample.frame>=0 && frame!=forecast_sample.frame) {
    const auto sample=forecast_sample;
    forecast_sample=ForecastSample{};
    const int id=sample.id;
    if(frame==sample.frame+1 && id>=0 && id<IDS && s.ship_set[id] &&
       s.camera_set[id] && NoNet::get_ship(id)==sample.ship) {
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
  if(frame_trace) {
    frame_trace_interval=frame_trace_prev>0?last_frame-frame_trace_prev:0;
    frame_trace_prev=last_frame;
    frame_trace_convert=Video::t_convert;
    frame_trace_present=Video::t_present;
  }
  frame_active=0;
  blend=0;
  alpha=1;
  forecast_heading=-1;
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
        policy.timed=blend;
        policy.consecutive=o.frame==frame-1 && o.camera_set[id] && o.ship_set[id];
        policy.local_ship=id==NoNet::get_this_id();
        policy.focused=SDL_GetKeyboardFocus()!=NULL;
        policy.demo=KbdStat::is_demo();
        policy.network=NoNet::is_network_mode();
        policy.paused=Game::get_paused()!=0;
        policy.menu=Menu::in_use()!=0;
        policy.supported_motion=true; // predict_visual checks the ship's mode/device/shake.
        policy.elapsed=last_frame-tick_time;
        policy.tick_duration=tick_seconds();
        if(ff_render::prediction_allowed(policy)) {
          Spot target, camera;
          int heading;
          if(ship->predict_visual(target.x,target.y,camera.x,camera.y,heading)) {
            // Reject discontinuities, including a jump in the confirmed snapshots.
            const long long delta[]={
              n.ship[id].x-o.ship[id].x,n.ship[id].y-o.ship[id].y,
              n.camera[id].x-o.camera[id].x,n.camera[id].y-o.camera[id].y,
              target.x-n.ship[id].x,target.y-n.ship[id].y,
              camera.x-n.camera[id].x,camera.y-n.camera[id].y};
            bool jump=false;
            for(long long d:delta) if(d>MAX_CAMERA_STEP||d<-MAX_CAMERA_STEP) jump=true;
            if(!jump) {
              const double f=ff_render::prediction_fraction(policy.elapsed,policy.tick_duration);
              ship_fine.x=ff_render::prediction_position(n.ship[id].x,target.x,f);
              ship_fine.y=ff_render::prediction_position(n.ship[id].y,target.y,f);
              c.x=ff_render::prediction_position(n.camera[id].x,camera.x,f);
              c.y=ff_render::prediction_position(n.camera[id].y,camera.y,f);
              const int delta=Turn::sub_angle(ship->get_angle(),heading);
              forecast_heading=(ship->get_angle()+int(delta*f)+Mp::TURNQUALITY)%Mp::TURNQUALITY;
              if(prediction_stats)
                forecast_sample=ForecastSample{frame,id,ship,target,camera,heading,f};
            }
          }
        }
      }
    }
  }
  cam=c;
  cam_x=(double)c.x/ONE;
  cam_y=(double)c.y/ONE;
  for (int i=0;i<TABLE_SIZE;i++) visual[i].v=NULL;
  View::for_each(prepare_object);
  Level &level=world->get_level();
  for (int i=1;i<9;i++)
  {
    const float mx=level.plane[gamemanager->get_sublevel()][i].mulx;
    const float my=level.plane[gamemanager->get_sublevel()][i].muly;
    PlaneTransform &p=planes[i];
    plane_origin(mx,my,p.origin,p.fx,p.fy);
    // Recover the actual legacy raster camera from the prepared origin.
    const int s=scale();
    p.sample_x=ff_render::from_raster(ff_render::exact_plane_camera(cam.x,s,mx),s*p.origin[0]-p.fx).sample_offset();
    p.sample_y=ff_render::from_raster(ff_render::exact_plane_camera(cam.y,s,my),s*p.origin[1]-p.fy).sample_offset();
  }
}

void Smooth::end_frame(void)
{
  frame_active=0;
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

bool Smooth::visual_position(Visible *v,long long &x,long long &y,long long &cx,long long &cy)
{
  if (!frame_active||!v||is_screen_space(v)) return false;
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

double Smooth::visual_fraction(void) {return frame_active?alpha:1.0;}

bool Smooth::subpixel_active(void)
{
  return frame_active && cpu_subpixel;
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
  if(subpixel_active()) {
    long long x,y;
    int standing;
    resolve_object_position(v,x,y,standing);
    const int s=scale();
    // Standing objects retain their artwork anchor but share the exact camera.
    const long long px=standing?int64_t(to_pixels(x))*ONE:x*s;
    const long long py=standing?int64_t(to_pixels(y))*ONE:y*s;
    const long long rx=px-cam.x*s-int64_t(screen_pixels(x,cam.x,standing))*ONE;
    const long long ry=py-cam.y*s-int64_t(screen_pixels(y,cam.y,standing))*ONE;
    screen.set_fractional_residual(rx,ry);
  }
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

bool Smooth::prepared_plane_sample_offset(int plane,double &x,double &y)
{
  x=y=0;
  if (!frame_active||plane<1||plane>=9) return false;
  x=planes[plane].sample_x;
  y=planes[plane].sample_y;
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
  if(frame_trace) {frame_trace_step+=seconds; ++frame_trace_ticks;}
}

void Smooth::fps_frame(double draw_seconds)
{
  tm_draw+=draw_seconds;
  tm_n++;
  double now=now_seconds();
  if(frame_trace) {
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

int Smooth::ship_phase(Visible *ship,int original,int first,int dirs)
{
  if (!frame_active||ship!=ship_v||forecast_heading<0||dirs<=0) return original;
  int a=(forecast_heading+Mp::TURNQUALITY/dirs/2)%Mp::TURNQUALITY;
  return first+((a*((dirs<<16)/Mp::TURNQUALITY))>>16);
}
