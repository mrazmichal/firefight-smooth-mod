// Mods: smooth scrolling (smooth.h). Code written for the port, 0BSD (LICENSE).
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
  Entry table[TABLE_SIZE];
};

Step steps[2];          // the last two steps, by frame parity
Spot live_camera[IDS];
int live_camera_frame[IDS];

double tick_time=0;     // when the last step should have happened, seconds
double last_frame=0;    // when the last frame started drawing
double refresh_gap=1.0/60;
int frames_after_step=0,frames_between=0;  // for the log

// The frame being drawn
double alpha=1;
int blend=0;            // steps[prev] holds the step before the current one
int cur_step=0,prev_step=1;
double cam_x=0,cam_y=0; // the drawing camera, units
int shift_x=0,shift_y=0;// its pixels minus the simulation camera's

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
    s.camera_set[i]=0;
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

int to_pixels(long long fine)  // 16.16 units to whole pixels of the 640x400 picture
{
  return (int)floor_div(fine*2,ONE);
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
  frame_active=0;
  in_main_loop=0;
}

void Smooth::set_camera(int id,long long fx,long long fy)
{
  if (smooth_mode==OFF||id<0||id>=IDS)
    return;
  live_camera[id].x=fx;
  live_camera[id].y=fy;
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
        c=live_camera[ID];
    }
    s.camera[ID]=c;
    s.camera_set[ID]=1;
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
  Spot c={(long long)world->get_x()*ONE,(long long)world->get_y()*ONE};
  if ((id>=0)&&(id<IDS)&&steps[cur_step].camera_set[id])
  {
    c=steps[cur_step].camera[id];
    if (blend&&steps[prev_step].camera_set[id])
    {
      const Spot &p=steps[prev_step].camera[id];
      c.x=blended(p.x,c.x,MAX_CAMERA_STEP);
      c.y=blended(p.y,c.y,MAX_CAMERA_STEP);
    }
  }
  cam_x=(double)c.x/ONE;
  cam_y=(double)c.y/ONE;
  shift_x=to_pixels(c.x)-2*world->get_x();
  shift_y=to_pixels(c.y)-2*world->get_y();
}

void Smooth::end_frame(void)
{
  frame_active=0;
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
  long long x=v->get_fine_x();
  long long y=v->get_fine_y();
  if (blend)
  {
    const Entry *e=find_object(steps[prev_step],v);
    if (e&&(e->type==&typeid(*v)))
    {
      x=blended(e->p.x,x,MAX_OBJECT_STEP);
      y=blended(e->p.y,y,MAX_OBJECT_STEP);
    }
  }
  int fx=to_pixels(x)-2*v->get_x()-shift_x;
  int fy=to_pixels(y)-2*v->get_y()-shift_y;
  screen.set_fine(refx,refy,fx,fy);
}

void Smooth::plane_origin(float mulx,float muly,int *lmin,int &fx,int &fy)
{
  int px=ifloor(2.0*(double)mulx*cam_x);
  int py=ifloor(2.0*(double)muly*cam_y);
  lmin[0]=(int)floor_div(px,2);
  lmin[1]=(int)floor_div(py,2);
  fx=2*lmin[0]-px;
  fy=2*lmin[1]-py;
}

int Smooth::parallax_fine(double mul,int w,int vertical)
{
  if (!frame_active)
    return 0;
  double cam=vertical?cam_y:cam_x;
  return -(ifloor(2.0*mul*cam)-2*w);
}

double Smooth::parallax_delta(double mul,int w,int vertical)
{
  if (!frame_active)
    return 0;
  double cam=vertical?cam_y:cam_x;
  return mul*cam-w;
}
