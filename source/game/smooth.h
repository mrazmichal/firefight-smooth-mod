#ifndef _SMOOTH_H_INCLUDED
#define _SMOOTH_H_INCLUDED

// Mods: smooth scrolling, for the drawing only. The simulation keeps its 320x200 units, its 30 Hz
// steps and its integer camera (World's posit_table), so demos and network play are unchanged.
//
// - Fine positions: the camera, the level planes, the backdrop, the fog, the clouds and the
//   objects are drawn at whole pixels of the 640x400 picture (half a unit), from the fractions
//   the simulation already keeps (Posit's 16.16 position, ScrCatch's look-ahead). Each parallax
//   plane is rounded once, from the camera, instead of from the already rounded camera.
// - In-between frames: while the game waits for its next step, the display draws more frames,
//   at the positions between the last two steps (so the picture is one step late). A 60 Hz
//   display then shows 60 different frames a second.
//
// Settings [Mods] smooth: 2 = both (default), 1 = fine positions only, 0 = off (as before).
// The engine switch smooth=<n> overrides it without saving. In-between frames need the clock:
// headless and --fast runs only get the fine positions.

class Visible;

class Smooth
{
  public:
  static bool interpolated_frames_enabled() { return smooth_mode==FRAMES; }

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
   static void set_camera(int id,long long fx,long long fy,long long sx,long long sy);
   static void tick_done(void);            // after each simulation step of Game::main_loop

   // Game::main_loop
   static int  in_main_loop;               // the mission scheduler may draw an in-between frame
   static int  frame_due(void);            // KbdStat::run: time for an in-between frame
   static void begin_frame(int after_step);
   static void fps_note_tick(void);   // mods: fps, a simulation step ran
   static int  fps_poll_key(void);    // 1 when the counter should toggle (` key, or [Mods] fps=1 at the start)
   static double now(void);
   static int  fps_steps(void);
   static void fps_step(double seconds);        // one simulation step took this long
   static void fps_frame(double draw_seconds);  // one frame drawn: draw_seconds in display_service
   static const char *fps_timing(void);         // "draw 9.1 conv 1.2 pres 8.0 ms" averages over the last second       // steps a second, for the counter
   static void end_frame(void);

   // The drawing
   static int  active(void) {return frame_active;}
   static int ship_phase(Visible *ship,int original,int first,int dirs);
   static double weather_fraction(void); // 1 outside consecutive interpolated frames
   static void view_object(Screen& screen,Visible *v,int plane,int refx,int refy);  // View::run
   // Shifts what is drawn at the screen's current origin so that v's whole-unit spot (ax, ay)
   // shows where v does (the radar on plane 9); clear_fine ends it. No-op when inactive.
   static void fine_at(Screen& screen,Visible *v,int ax,int ay);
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
   // Exact camera in 16.16 picture pixels for the ground-lock rounding of native renderers.
  static bool plane_camera16(int plane,long long &x16,long long &y16);
  static int  parallax_fine(double mul,int w,int vertical);  // backdrop and fog: pixels
   static double parallax_delta(double mul,int w,int vertical); // clouds: units, unrounded
   static int  ifloor(double v) {int i=(int)v; return (v<i)?i-1:i;}  // no math.h (headers.h)
  private:
   static int smooth_mode;
   static int frame_active;
};

#endif
