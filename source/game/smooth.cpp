// Mods: smooth scrolling (smooth.h). Code written for the port, 0BSD (LICENSE).
// MSVC needs the CRT math declarations before the legacy headers define _INC_MATH.
#ifdef _MSC_VER
#include <math.h>
#endif
#include "smooth_prediction.h"
#include "headers.h"
#include <SDL.h>
#include <typeinfo>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

int Smooth::smooth_mode=Smooth::OFF;
int Smooth::frame_active=0;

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
struct Motion { ff_prediction::Axis x,y; };

struct Entry
{
  Visible *v;
  const std::type_info *type;
  Spot p;
  Motion motion;
  bool has_altitude;
  Spot ground;
  Motion ground_motion;
  ff_prediction::Altitude altitude;
};

enum {TABLE_SIZE=2048};  // a power of two, over View::max_objects twice

struct Step
{
  int frame;            // KbdStat::local_frame() of that step, -1 when empty
  bool moving;
  double time, correction_time;
  Motion camera_motion[IDS],ship_motion[IDS];
  Spot camera[IDS];
  int camera_set[IDS];
  Spot ship[IDS];       // the ship where it set the camera (Myship::update_position)
  int ship_set[IDS];
  ff_prediction::Altitude altitude[IDS]; // separate from ground-plane motion
  Entry table[TABLE_SIZE];
};

Step steps[2];          // the last two steps, by frame parity
Spot live_camera[IDS];
Spot live_ship[IDS];
ff_prediction::Altitude live_altitude[IDS];
int live_camera_frame[IDS];

double next_frame=0;   // software fallback's absolute deadline
int fallback_hz=0;
double correction_tau=0; // optional correction in seconds
int last_view_id=-1,view_change_frame=-1;
double correction_weight=0;
int frames_after_step=0,frames_between=0;  // for the log

// The frame being drawn
double alpha=1;
int blend=0;            // steps[prev] holds the step before the current one
int cur_step=0,prev_step=1;
Spot cam={0,0};         // the same, 16.16
int sim_cam_x=0,sim_cam_y=0;  // the simulation's camera (World::get_x), which View::run draws at
Visible *ship_v=NULL;   // the followed ship, drawn at ship_fine (with the camera's blend)
Spot ship_fine={0,0};
Spot ship_ground={0,0};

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
  s.moving=false;
  s.time=s.correction_time=0;
  for (int i=0;i<IDS;i++)
  {
    s.camera_set[i]=s.ship_set[i]=0;
    s.camera_motion[i]=s.ship_motion[i]=Motion{};
    s.altitude[i]=ff_prediction::Altitude{};
  }
  for (int i=0;i<TABLE_SIZE;i++)
    s.table[i].v=NULL;
}

Step *filling=NULL;
const Entry *find_object(const Step &s,Visible *v);

bool continuous(Spot a,Spot b,long long limit)
{
  const long long dx=b.x-a.x,dy=b.y-a.y;
  return dx>=-limit&&dx<=limit&&dy>=-limit&&dy<=limit;
}

Motion make_motion(Spot a,Spot b,const Motion& old,const Step& prev,const Step& cur,long long limit)
{
  if(!prev.moving||!cur.moving||prev.frame!=cur.frame-1||!continuous(a,b,limit))
    return {};
  const double period=tick_seconds();
  const double t=cur.correction_time;
  const double old_alpha=ff_prediction::fraction(t-prev.time,period);
  const double new_alpha=ff_prediction::fraction(t-cur.time,period);
  const double weight=ff_prediction::decay(t-prev.correction_time,correction_tau);
  return {ff_prediction::update(a.x,b.x,old.x,old_alpha,new_alpha,weight,correction_tau>0,limit),
          ff_prediction::update(a.y,b.y,old.y,old_alpha,new_alpha,weight,correction_tau>0,limit)};
}

Spot predict(Spot p,const Motion& m)
{
  return {ff_prediction::sample(p.x,m.x,alpha,correction_weight),
          ff_prediction::sample(p.y,m.y,alpha,correction_weight)};
}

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
      e.motion=Motion{};
      e.has_altitude=v->has_visual_climb();
      e.ground=e.p;
      e.ground_motion=Motion{};
      e.altitude={};
      if(e.has_altitude) {
        const int dir=v->visual_climb_dir(filling->frame);
        e.altitude=ff_prediction::altitude(v->visual_height(),Mp::PIXELSBETWEENPLANES,
          v->visual_climb_remainder(dir),v->visual_climb_period(),KbdStat::time(),dir);
        e.ground.y+=e.altitude.ground_offset;
      }
      const Step& previous=steps[(filling->frame&1)^1];
      const Entry* old=find_object(previous,v);
      if(old&&old->type==e.type) {
        e.motion=make_motion(old->p,e.p,old->motion,previous,*filling,MAX_OBJECT_STEP);
        if(e.has_altitude && old->has_altitude)
          e.ground_motion=make_motion(old->ground,e.ground,old->ground_motion,previous,*filling,MAX_OBJECT_STEP);
      }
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

int is_screen_space(Visible *v)
{
  // Drawn at screen coordinates, not at the camera; the ones with a parallax shift themselves.
  return dynamic_cast<Background*>(v)||dynamic_cast<Fog*>(v)||dynamic_cast<Cloud*>(v)||
         dynamic_cast<Fire*>(v)||dynamic_cast<Rain*>(v)||dynamic_cast<Snow*>(v)||dynamic_cast<Night*>(v)||
         dynamic_cast<DispInfo*>(v)||dynamic_cast<Countdown*>(v);
}

}  // namespace

void Smooth::init(void)
{
  static int done=0;
  if (done)
    return;
  done=1;
  int req=(int)Cmd_line::get_int("smooth",FRAMES);
  if (req<OFF) req=OFF;
  if (req>FRAMES) req=FRAMES;
  smooth_mode=req;
  int correction_ms=(int)Cmd_line::get_int("prediction_correction",0);
  if(correction_ms<0) correction_ms=0;
  if(correction_ms>50) correction_ms=50;
  correction_tau=correction_ms/1000.0;
  SYSINFO("mods: smooth scrolling %s (prediction correction %d ms)",
          (req==FRAMES)?"display-paced prediction":(req==FINE)?"fine positions only":"off",
          correction_ms);
}

void Smooth::mission_end(void)
{
  if (frames_after_step||frames_between)
    MESSAGE("mods: smooth scrolling drew %d frames after a step and %d in between",
            frames_after_step,frames_between);
  frames_after_step=frames_between=0;
  restart_visual();
}

void Smooth::restart_visual(void)
{
  clear_step(steps[0]);
  clear_step(steps[1]);
  for(int i=0;i<IDS;++i) live_camera_frame[i]=-1;
  for(auto& entry:visual) entry.v=nullptr;
  filling=nullptr;
  end_frame();
  next_frame=0;
  fallback_hz=0;
  last_view_id=view_change_frame=-1;
}

void Smooth::mission_start(void)
{
  init();
  restart_visual();
}

void Smooth::set_camera(int id,long long fx,long long fy,long long sx,long long sy,
                        int height,int climb_remainder,int climb_period,int climb_ticks,int climb_direction)
{
  if (smooth_mode==OFF||id<0||id>=IDS)
    return;
  live_camera[id].x=fx;
  live_camera[id].y=fy;
  live_ship[id].x=sx;
  live_ship[id].y=sy;
  live_altitude[id]=ff_prediction::altitude(height,Mp::PIXELSBETWEENPLANES,
      climb_remainder,climb_period,climb_ticks,climb_direction);
  live_camera_frame[id]=KbdStat::local_frame();
}

void Smooth::tick_done(bool motion)
{
  if (smooth_mode==OFF)
    return;
  int frame=KbdStat::local_frame();
  Step &s=steps[frame&1];
  clear_step(s);
  s.frame=frame;
  const Step& previous=steps[(frame&1)^1];
  s.moving=motion;
  s.correction_time=now_seconds();
  const double period=tick_seconds();
  const double nominal=previous.time+period;
  // Anchor the local presentation clock to consumed steps; re-anchor after a
  // stall or reset. Do not invent a timestamp for a delayed network packet.
  s.time=(previous.frame==frame-1 && previous.time>0 &&
          nominal<=s.correction_time && s.correction_time-nominal<=period)
          ?nominal:s.correction_time;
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
        // Predict ground-plane movement independently of the quantised height.
        // Add the authoritative altitude to recover ground Y; subtract the
        // continuous, bounded visual altitude at presentation time.
        s.altitude[ID]=live_altitude[ID];
        c.y+=s.altitude[ID].ground_offset;
        s.ship[ID].y+=s.altitude[ID].ground_offset;
        s.ship_set[ID]=1;
      }
    }
    s.camera[ID]=c;
    s.camera_set[ID]=1;
    if(previous.camera_set[ID] && previous.ship_set[ID]==s.ship_set[ID] &&
       continuous(previous.camera[ID],c,MAX_CAMERA_STEP) &&
       (!s.ship_set[ID]||continuous(previous.ship[ID],s.ship[ID],MAX_CAMERA_STEP)))
    {
      s.camera_motion[ID]=make_motion(previous.camera[ID],c,previous.camera_motion[ID],previous,s,MAX_CAMERA_STEP);
      if(s.ship_set[ID])
        s.ship_motion[ID]=make_motion(previous.ship[ID],s.ship[ID],previous.ship_motion[ID],previous,s,MAX_CAMERA_STEP);
    }
  }
  filling=&s;
  View::for_each(note_object);
  filling=NULL;

}

bool Smooth::high_fps_enabled()
{
  return smooth_mode==FRAMES && !Eem::untimed && !Comm::headless;
}

void Smooth::wait_for_frame()
{
  if(Video::presentation_paced())
  {
    next_frame=0;
    fallback_hz=0;
    return;
  }
  const int hz=Video::display_refresh_rate();
  const double period=1.0/hz;
  double now=now_seconds();
  if(hz!=fallback_hz || next_frame==0 || now-next_frame>period)
    next_frame=now;
  fallback_hz=hz;
  // Absolute deadlines avoid accumulating millisecond sleep rounding.
  while(now<next_frame)
  {
    unsigned ms=(unsigned)((next_frame-now)*1000);
    SDL_Delay(ms?ms:1);
    now=now_seconds();
  }
  next_frame+=period;
  if(next_frame<=now) next_frame=now+period;
}

void Smooth::forget_object(Visible *v)
{
  // Preserve the open-addressing probe chain. The next occupant of the same
  // address must never inherit motion or a correction from the old object.
  for(auto& step:steps)
    if(const Entry* e=find_object(step,v))
      const_cast<Entry*>(e)->type=nullptr;
}

void Smooth::begin_frame(int after_step)
{
  if (after_step) frames_after_step++; else frames_between++;
  const double frame_time=now_seconds();
  end_frame();
  if (smooth_mode==OFF)
    return;
  int frame=KbdStat::local_frame();
  cur_step=frame&1;
  prev_step=cur_step^1;
  if (steps[cur_step].frame!=frame)
    return;  // the step wasn't noted (a step outside Game::main_loop): draw as before
  frame_active=1;
  int id=world->get_current_displayed();
  if(id!=last_view_id)
  {
    last_view_id=id;
    view_change_frame=frame;
  }
  blend=high_fps_enabled() && steps[prev_step].frame==frame-1 &&
        steps[cur_step].moving && steps[prev_step].moving && view_change_frame!=frame;
  if (blend)
  {
    alpha=ff_prediction::fraction(frame_time-steps[cur_step].time,tick_seconds());
    correction_weight=ff_prediction::decay(frame_time-steps[cur_step].correction_time,correction_tau);
  }
  sim_cam_x=world->get_x();
  sim_cam_y=world->get_y();
  Spot c={(long long)sim_cam_x*ONE,(long long)sim_cam_y*ONE};
  ship_v=NULL;
  if ((id>=0)&&(id<IDS)&&steps[cur_step].camera_set[id])
  {
    const Step &n=steps[cur_step];
    c=n.camera[id];
    int has_ship=n.ship_set[id];
    Spot sh=n.ship[id];
    if(blend)
    {
      // Both transforms were invalidated together at tick_done on a jump.
      // Applying the same time and decay keeps their relative look-ahead coherent.
      c=predict(c,n.camera_motion[id]);
      if(has_ship)
        sh=predict(sh,n.ship_motion[id]);
    }
    if (has_ship)
    {
      // The climb speed is known from the original accumulator, not inferred
      // from alternating integer steps. Apply exactly the same height to the
      // ship and camera, and never overshoot the top or bottom.
      const long long h=ff_prediction::sample_altitude(n.altitude[id],blend?alpha:0);
      c.y-=h;
      ship_ground=sh;
      sh.y-=h;
      Myship *ship=NoNet::get_ship(id);
      ship_v=ship?(Visible*)ship:NULL;
      ship_fine=sh;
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
    const int s=scale();
    Screen::prepare_plane_exact(cam.x,cam.y,s,plane.mulx,plane.muly,p.origin,
                                p.fx16,p.fy16,p.cam16x,p.cam16y);
  }
}

double Smooth::weather_fraction(void)
{
  // The weather emitter predicts from the current state using the next known
  // velocity; it no longer interpolates backwards to the previous tick.
  return frame_active?(blend?alpha:0.0):-1.0;
}

void Smooth::end_frame(void)
{
  frame_active=0;
  ship_v=nullptr;
  ship_fine={0,0};
  ship_ground={0,0};
  cam={0,0};
  blend=0;
  alpha=1;
  correction_weight=0;
}

// The shift (in pixels) that puts what v draws at its whole-unit position (ax, ay) where the
// position model wants it (screen_pixels); View::run's origin is the simulation's camera.
// All player ships use the same height/ground decomposition when a matching
// tick snapshot exists. The followed ship shares the camera's prepared result.
static bool ship_positions(Visible *v,Spot& airborne,Spot& ground)
{
  if(v==ship_v && v)
  {
    airborne=ship_fine;
    ground=ship_ground;
    return true;
  }
  Myship* ship=dynamic_cast<Myship*>(v);
  if(!ship) return false;
  const int id=ship->get_id();
  const Step& n=steps[cur_step];
  if(id<0||id>=IDS||!n.ship_set[id]||NoNet::get_ship(id)!=ship) return false;
  const auto& altitude=n.altitude[id];
  const Spot raw=n.ship[id];
  // A teleport or other authoritative move after update_position invalidates
  // this snapshot. Leave the existing generic visual path in charge.
  if(raw.x!=ship->get_fine_x() ||
     raw.y-altitude.ground_offset!=ship->get_fine_y() ||
     altitude.ground_offset!=static_cast<long long>(ship->get_down_y()-ship->get_y())*ONE)
    return false;
  ground=blend?predict(raw,n.ship_motion[id]):raw;
  airborne=ground;
  airborne.y-=ff_prediction::sample_altitude(altitude,blend?alpha:0);
  return true;
}

// All non-player climb users get the same bounded height model. Ground
// prediction uses ground-plane deltas, not the airborne Y displacement.
static bool climbing_positions(Visible *v,Spot& airborne,Spot& ground)
{
  if(!v || !v->has_visual_climb()) return false;
  const Entry* e=find_object(steps[cur_step],v);
  if(!e || e->type!=&typeid(*v) || !e->has_altitude ||
     e->p.x!=v->get_fine_x() || e->p.y!=v->get_fine_y() ||
     e->altitude.ground_offset!=static_cast<long long>(v->visual_height())*ONE)
    return false;
  ground=blend?predict(e->ground,e->ground_motion):e->ground;
  airborne=ground;
  airborne.y-=ff_prediction::sample_altitude(e->altitude,blend?alpha:0);
  return true;
}

static void resolve_object_position(Visible *v,long long &x,long long &y,int &standing)
{
  x=v->get_fine_x();
  y=v->get_fine_y();
  standing=0;
  Spot airborne,ground;
  if (ship_positions(v,airborne,ground) || climbing_positions(v,airborne,ground))
  {
    x=airborne.x;
    y=airborne.y;
  }
  else
  {
    const Entry *e=find_object(steps[prev_step],v);
    if (e&&((e->type!=&typeid(*v))||(steps[prev_step].frame!=steps[cur_step].frame-1)))
      e=NULL;
    const Entry* current=find_object(steps[cur_step],v);
    if(blend&&current&&current->type==&typeid(*v)&&current->p.x==x&&current->p.y==y)
    {
      Spot p=predict(current->p,current->motion);
      x=p.x;
      y=p.y;
    }
    if(e&&e->p.x==x&&e->p.y==y&&
       (!current||(current->p.x==x&&current->p.y==y)))
      standing=1;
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
  screen.set_fine_object(refx,refy,fx,fy,ax,ay,sim_cam_x,sim_cam_y,scale,
    [&](long long& x,long long& y,long long& cx,long long& cy) {
      // Already checked above, and set_fine_object invokes this synchronously.
      int standing;
      resolve_object_position(v,x,y,standing);
      cx=cam.x; cy=cam.y;
      return true;
    });
}

bool Smooth::ship_shadow(Screen& screen,Visible *v,int ax,int ay)
{
  if(!frame_active) return false;
  Spot airborne,ground;
  if(!ship_positions(v,airborne,ground) && !climbing_positions(v,airborne,ground)) return false;
  const int s=scale();
  const int fx=screen_pixels(ground.x,cam.x,0)-s*(ax-sim_cam_x);
  const int fy=screen_pixels(ground.y,cam.y,0)-s*(ay-sim_cam_y);
  const int refx=-sim_cam_x,refy=-sim_cam_y;
  screen.set_fine_object(refx,refy,fx,fy,ax,ay,sim_cam_x,sim_cam_y,scale,
    [&](long long& x,long long& y,long long& cx,long long& cy) {
      x=ground.x; y=ground.y; cx=cam.x; cy=cam.y;
      return true;
    });
  return true;
}

bool Smooth::ground_origin(Screen& screen,Visible *v)
{
  if(!frame_active || !v || !v->has_visual_climb()) return false;
  return ship_shadow(screen,v,v->get_x(),v->get_y()+v->visual_height());
}

void Smooth::historical_pose_origin(Screen& screen,int ax,int ay,
    long long x,long long y,long long next_x,long long next_y)
{
  if(!frame_active) return;
  // Unlike the live ship, a delayed pose has a known next sample. Interpolate
  // forward by the same frame fraction; do not blend across teleports/wraps.
  if(blend && continuous(Spot{x,y},Spot{next_x,next_y},MAX_CAMERA_STEP)) {
    x+=static_cast<long long>((next_x-x)*alpha);
    y+=static_cast<long long>((next_y-y)*alpha);
  }
  world_pose_origin(screen,ax,ay,x,y);
}

void Smooth::predicted_pose_origin(Screen& screen,int ax,int ay,long long x,long long y,long long vx,long long vy)
{
  if(!frame_active) return;
  if(blend) {
    x+=std::llround(vx*alpha);
    y+=std::llround(vy*alpha);
  }
  world_pose_origin(screen,ax,ay,x,y);
}

void Smooth::world_pose_origin(Screen& screen,int ax,int ay,long long x,long long y)
{
  if(!frame_active) return;
  const int s=scale();
  const int fx=screen_pixels(x,cam.x,0)-s*(ax-sim_cam_x);
  const int fy=screen_pixels(y,cam.y,0)-s*(ay-sim_cam_y);
  screen.set_fine_object(screen.ox,screen.oy,fx,fy,ax,ay,sim_cam_x,sim_cam_y,scale,
    [&](long long& px,long long& py,long long& cx,long long& cy) {
      px=x; py=y; cx=cam.x; cy=cam.y;
      return true;
    });
}

void Smooth::world_particle_origin(Screen& screen,double dy)
{
  if(!frame_active) return;
  const int s=scale();
  const long long fy16=static_cast<long long>(dy*65536.0);
  const int fx=screen_pixels(0,cam.x,0)+s*sim_cam_x;
  const int fy=screen_pixels(fy16,cam.y,0)+s*sim_cam_y;
  screen.set_fine_object(screen.ox,screen.oy,fx,fy,0,0,sim_cam_x,sim_cam_y,scale,
    [&](long long& x,long long& y,long long& cx,long long& cy) {
      x=0; y=fy16; cx=cam.x; cy=cam.y;
      return true;
    });
}

void Smooth::fine_at(Screen& screen,Visible *v,int ax,int ay)
{
  if (!frame_active||!v)
    return;
  int fx,fy;
  object_shift(v,ax,ay,fx,fy);
  // Scene targets: the same exact shift and ground-lock rounding as view_object, so the radar
  // follows its ship or target in whole drawable pixels like everything else.
  screen.set_fine_object(screen.ox,screen.oy,fx,fy,ax,ay,sim_cam_x,sim_cam_y,scale,
    [&](long long& x,long long& y,long long& cx,long long& cy) {
      return visual_position(v,x,y,cx,cy);
    });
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
  return Screen::plane_camera_pixels(c,scale(),mul);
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

// Mods: fps. The ` key (grave, left of 1) toggles the frame counter (as Ctrl+Alt+F does).
// It also counts simulation steps a second. Drawing only: it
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

// Diagnostic clock only. Keep the simulation/prediction timebase untouched.
double Smooth::timing_now(void)
{
#ifdef __EMSCRIPTEN__
  return emscripten_get_now()/1000.0;
#else
  return now_seconds();
#endif
}
