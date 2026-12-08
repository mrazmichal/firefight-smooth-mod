#ifndef _SMOOTH_H_INCLUDED
#define _SMOOTH_H_INCLUDED

// Mods: smooth scrolling, for the drawing only. The simulation keeps its 320x200 units, its 30 Hz
// steps and its integer camera (World's posit_table), so demos and network play are unchanged.
//
// - Fine positions: the camera, the level planes, the backdrop, the fog, the clouds and the
//   objects are drawn at whole pixels of the 640x400 picture (half a unit), from the fractions
//   the simulation already keeps (Posit's 16.16 position, ScrCatch's look-ahead). Each parallax
//   plane is rounded once, from the camera, instead of from the already rounded camera.
// - High FPS: timed missions render at the display cadence and extrapolate one
//   tick at most from the last two authoritative positions. No mandatory tick delay.
//   The prediction is drawing-only. Optional prediction_correction=<ms> enables
//   exponentially decaying offsets (default 0, experimental).
// Engine switches: smooth=2 (default) = high FPS, 1 = fine positions only,
// 0 = off. Headless/fast runs never predict and retain their legacy stepping.

class Visible;

class Smooth
{
  public:
  static bool high_fps_enabled();

   enum Mode
   {
     OFF    =0,
     FINE   =1,
     FRAMES =2
   };
   static void init(void);
   static void mission_start(void);        // Game::loop_init: forget the last mission
   static void restart_visual(void);       // invalidate borrowed pointers before world replacement
   static void mission_end(void);          // Game::loop_quit: logs the frame counts
   static int  mode(void) {return smooth_mode;}

   // The simulation side (writes only Smooth's own state)
   // Myship: the camera and the ship where it set it, 16.16 units
   static void set_camera(int id,long long fx,long long fy,long long sx,long long sy,
                          int height,int climb_remainder,int climb_period,int climb_ticks,int climb_direction);
   static void tick_done(bool motion);            // after each simulation step of Game::main_loop

   // Game::main_loop
   static void wait_for_frame();          // software pacing only if presentation is not paced
   static void forget_object(Visible *v);  // invalidate history on destruction/address reuse
   static void begin_frame(int after_step);
   static void fps_note_tick(void);   // mods: fps, a simulation step ran
   static int  fps_poll_key(void);    // 1 when the counter should toggle (` key)
   static double now(void);
  static double timing_now(void);
   static int  fps_steps(void);
   static void fps_step(double seconds);        // one simulation step took this long
   static void fps_frame(double draw_seconds);  // one frame drawn: draw_seconds in display_service
   static const char *fps_timing(void);         // "draw 9.1 conv 1.2 pres 8.0 ms" averages over the last second       // steps a second, for the counter
   static void end_frame(void);

   // The drawing
   static int  active(void) {return frame_active;}
   static void world_particle_origin(Screen& screen,double dy); // world-space emitter, no ship motion
    // Draw a delayed historical pose at a fractional world position, using
    // the same camera and pixel rounding as other world sprites.
    // Exact world-space particle anchor; velocity is in 16.16 units per tick.
    static void world_pose_origin(Screen& screen,int ax,int ay,long long x,long long y);
    static void predicted_pose_origin(Screen& screen,int ax,int ay,long long x,long long y,long long vx,long long vy);
    static void historical_pose_origin(Screen& screen,int ax,int ay,
        long long x,long long y,long long next_x,long long next_y);
   static double weather_fraction(void); // forward prediction fraction, -1 outside a smooth frame
   static void view_object(Screen& screen,Visible *v,int plane,int refx,int refy);  // View::run
   // Shifts what is drawn at the screen's current origin so that v's whole-unit spot (ax, ay)
   // shows where v does (the radar on plane 9); clear_fine ends it. No-op when inactive.
   static void fine_at(Screen& screen,Visible *v,int ax,int ay);
    // Temporarily use the ship's predicted ground anchor instead of its airborne anchor.
    static bool ship_shadow(Screen& screen,Visible *v,int ax,int ay);
    // Ground-anchored shadow/top-plane sprite for any tracked climb object.
    static bool ground_origin(Screen& screen,Visible *v);
   // Read-only frame position and camera, in signed 16.16 before rounding.
   // Inactive or screen-space objects leave all output arguments unchanged.
   static bool visual_position(Visible *v,long long &x,long long &y,
                               long long &cx,long long &cy);
   static Visible *followed_ship(void);  // the ship the camera follows, NULL when inactive
   static int  pixels_per_unit(void);    // pixels of the picture per unit
   static void plane_origin(float mulx,float muly,int *lmin,int &fx,int &fy);
   static void prepared_plane(int plane,int *lmin,int &fx,int &fy);
   // Exact picture-pixel residual relative to the same prepared gather origin.
   static bool prepared_plane_exact(int plane,long long &fx16,long long &fy16);
   // Exact camera in 16.16 picture pixels for the ground-lock rounding of scene renderers.
  static bool plane_camera16(int plane,long long &x16,long long &y16);
  static int  parallax_fine(double mul,int w,int vertical);  // backdrop and fog: pixels
   static double parallax_delta(double mul,int w,int vertical); // clouds: units, unrounded
   static int  ifloor(double v) {int i=(int)v; return (v<i)?i-1:i;}  // no math.h (headers.h)
  private:
   static int smooth_mode;
   static int frame_active;
};

#endif
