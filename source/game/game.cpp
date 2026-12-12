#include "headers.h"
#include "mobile_mouse_aim.h"
#include "1sp_viewport.h"
#include "1sp_gl.h"

#ifdef FF_BROWSER
#include <emscripten.h>
// Inject ordinary virtual actions before Eem records or transmits Player_state.
// Screen-relative aim and travel; analog motor mixing in single player.
// Keep the packet layout and old recorded mode-3 playback unchanged.
EM_JS(int, ff_mobile_enabled, (), {
  const ui=Module['ffTouch']; return ui && ui.enabled ? 1 : 0;
});
EM_JS(int, ff_mobile_sample, (int *out), {
  const ui=Module['ffTouch'];
  if (!ui || !ui.enabled) return 0;
  const v=ui.sample();
  for(let i=0;i<6;++i) HEAP32[(out>>2)+i]=v[i];
  return 1;
});
EM_JS(void, ff_mobile_scene, (int active,int pause_available,int objective_available,int mission_active), {
  const ui=Module['ffTouch']; if(ui&&(ui.enabled||!mission_active)) ui.scene(!!active,!!pause_available,!!objective_available,!!mission_active);
});
EM_JS(void, ff_mobile_pause_tick, (int before,int after,int local,int pulse,int allowed), {
  const ui=Module['ffTouch']; if(ui&&ui.pauseTick) ui.pauseTick(before,after,local,!!pulse,!!allowed);
});
EM_JS(void, ff_mobile_hud, (int w,int h,int wx,int wy,int ww,int wh,int step,
                            int ix,int iy,int iw,int ih), {
  const ui=Module['ffTouch']; if(ui&&ui.enabled) ui.setHud(w,h,wx,wy,ww,wh,step,ix,iy,iw,ih);
});
static bool mobile_gameplay()
{
  return !Menu::in_use() && !Game::get_paused() && !NetMsg::in_use() &&
         KbdStat::is_demo()!=KbdStat::PLAY_DEMO;
}
static void mobile_scene_update(bool active)
{
  // Paused missions are not active steering scenes, but must retain Resume.
  const bool pause_available=!Menu::in_use() && !NetMsg::in_use() &&
                             KbdStat::is_demo()!=KbdStat::PLAY_DEMO &&
                             (active || Game::get_paused());
  ff_mobile_scene(active,pause_available,active&&!NoNet::is_network_mode(),1);
}
// The engine's angles increase clockwise, with zero pointing up.
// Round the relative heading to the nearest 45-degree motor combination.
// Both axes may be active, but opposing motors never are.
static constexpr int mobile_movement_bits(int hull,int target)
{
  const int sector=((target-hull+Mp::TURNQUALITY+Mp::TURNQUALITY/16)/
                    (Mp::TURNQUALITY/8))%8;
  return sector==0?1:sector==1?1|8:sector==2?8:sector==3?2|8:
         sector==4?2:sector==5?2|4:sector==6?4:1|4;
}
static_assert(mobile_movement_bits(0,0)==1,"forward");
static_assert(mobile_movement_bits(0,Mp::EIGHTANGLE)==(1|8),"forward + right");
static_assert(mobile_movement_bits(0,Mp::QUARTANGLE)==8,"strafe right");
static_assert(mobile_movement_bits(0,3*Mp::EIGHTANGLE)==(2|8),"back + right");
static_assert(mobile_movement_bits(0,Mp::HALFANGLE)==2,"back");
static_assert(mobile_movement_bits(0,5*Mp::EIGHTANGLE)==(2|4),"back + left");
static_assert(mobile_movement_bits(0,6*Mp::EIGHTANGLE)==4,"strafe left");
static_assert(mobile_movement_bits(0,7*Mp::EIGHTANGLE)==(1|4),"forward + left");
static_assert(mobile_movement_bits(Mp::QUARTANGLE,3*Mp::EIGHTANGLE)==(1|8),"world southeast, hull east");
static_assert(mobile_movement_bits(Mp::HALFANGLE,3*Mp::EIGHTANGLE)==(1|4),"world southeast, hull south");
static_assert(mobile_movement_bits(7*Mp::EIGHTANGLE,0)==(1|8),"angle wrap");
static void mobile_complete(unsigned char *state,unsigned char *struck,
                            unsigned char *released,unsigned char *flags,int *directions)
{
  const bool active=mobile_gameplay();
  mobile_scene_update(active);
  int input[6]={};
  if (!ff_mobile_sample(input)) return;
  // Original keyboard steering and momentary turbo for the local touch player.
  // Keep the saved physical-device preferences untouched.
  *flags &= ~7;
  memset(state,0,VKEY_ARRAY_SIZE);
  memset(struck,0,VKEY_ARRAY_SIZE);
  memset(released,0,VKEY_ARRAY_SIZE);
  if (!active) return;
  auto hold=[&](int action) {
    const int code=RegData::Controls.VKeys[action];
    if(code>0 && code<VKEY_REF_SIZE) Bit::set(state,code);
  };
  auto pulse=[&](int action) {
    const int code=RegData::Controls.VKeys[action];
    if(code>0 && code<VKEY_REF_SIZE) Bit::set(struck,code);
  };
  int bits=input[0];
  // Use the original recorded TURBO_LOCKED user flag (Caps Lock), so
  // the momentary turbo action retains the engine's XOR semantics.
  if(bits&128) *flags|=4;
  // Bit 64 selects mouse-style travel/aim. Retain the old keyboard packet
  // in network games so unmodified desktop peers stay in sync.
  const bool mouse=(bits&64)&&!NoNet::is_network_mode();
  // Preserve the newer callback signature for old mode-3 demo playback.
  directions[0]=directions[1]=0;
  // Even at rest the mouse mode must preserve the last weapon heading.
  if(mouse) {
    *flags=(*flags&~3)|3;
    directions[1]=FFMobile::encode_mouse_aim(-1,Mp::TURNQUALITY);
  }
  // Only live joystick packets carry the desired screen movement vector.
  // Keep the old low-nibble actions as a fallback for older cached JS.
  if(input[4]||input[5]) {
    const int target=Turn::get_dangle(input[4],input[5]);
    if(!NoNet::is_network_mode()) {
      // Mode 3 codes 1..256 retain their old travel semantics.
      // Codes 257..512 identify the new independent analog motor mix.
      *flags=(*flags&~3)|3;
      directions[0]=(mouse?2:1)*Mp::TURNQUALITY+1+target;
      bits&=~15;
    } else {
      // Older multiplayer peers must still simulate ordinary digital keys.
      const int hull=NoNet::get_ship()->get_angle();
      bits=(bits&~15)|mobile_movement_bits(hull,target);
    }
  }
  if(bits&1) hold(RegData::ctl_MoveForward);
  if(bits&2) hold(RegData::ctl_MoveBack);
  if(bits&4) hold(RegData::ctl_StrafeLeft);
  if(bits&8) hold(RegData::ctl_StrafeRight);
  if(bits&16) hold(RegData::ctl_TurboShift);
  if(bits&32) hold(RegData::ctl_Fire1);
  if(input[1]||input[2]) {
    const int target=Turn::get_dangle(input[1],input[2]);
    if(mouse) {
      *flags=(*flags&~3)|3;
      directions[1]=FFMobile::encode_mouse_aim(target,Mp::TURNQUALITY);
    } else {
      const int delta=Turn::sub_angle(NoNet::get_ship()->get_angle(),target);
      // Keep the original rotation rate, with the old small error tolerance.
      if(delta>4) hold(RegData::ctl_MoveRight);
      else if(delta<-4) hold(RegData::ctl_MoveLeft);
    }
  }
  switch(input[3]) {
    case 1: pulse(RegData::ctl_Weapon1); break;
    case 2: pulse(RegData::ctl_Weapon2); break;
    case 3: pulse(RegData::ctl_Weapon3); break;
    case 4: pulse(RegData::ctl_Weapon4); break;
    case 5: pulse(RegData::ctl_Weapon5); break;
    case 6: pulse(RegData::ctl_Weapon6); break;
    case 7: pulse(RegData::ctl_PrevInvent); break;
    case 8: pulse(RegData::ctl_NextInvent); break;
    case 9: pulse(RegData::ctl_UseInvent); break;
  }
}
struct MobileMissionScope {
  bool enabled=false;
  MobileMissionScope() {
    if(!ff_mobile_enabled()||KbdStat::is_demo()==KbdStat::PLAY_DEMO) return;
    enabled=true;
    Vkey::browser_touch_complete=mobile_complete;
    const int x=Video::wide_extra-Op::DISPINFOORGX,y=-Op::DISPINFOORGY;
    ff_mobile_hud(Mp::SX+2*Video::wide_extra,Mp::SY,
      x+Op::DISPINFOWEAPX,y+Op::DISPINFOWEAPY,
      Op::DISPINFOWEAPSX,Op::DISPINFOWEAPSY,Op::DISPINFOWEAPSX+Op::DISPINFOWEAPSPACEX,
      x+Op::DISPINFOINVX,y+Op::DISPINFOINVY,Op::DISPINFOINVSX,Op::DISPINFOINVSY);
    mobile_scene_update(mobile_gameplay());
  }
  ~MobileMissionScope() {
    if(enabled) {Vkey::browser_touch_complete=nullptr;ff_mobile_scene(0,0,0,0);}
  }
};
#endif


DATE_STAMP;
char *builders_mbn="builders";
char *gobjects_mbn="game objects";
char *print_mbn="print";
char *menu_mbn="menu";
char *queue_mbn="queue";
char *list_mbn="list";
char *world_mbn="world";
char *gamemanager_mbn="game manager";
char *item_mbn="item";
char *ship_mbn="ship";
char *sound_mbn="sound";

static char patch_path_buffer[_MAX_PATH];
char *patch_path=NULL;

World *world=NULL;
GameManager *gamemanager=NULL;
int Game::capt=Game::IDLE;
// Presentation-to-update notification, never written into the message manager by drawing.
static bool screenshot_complete=false;

int Game::gamma_changed=0;
int Game::sfu=0;
int Game::sfu_timer=0;
int Game::display_sfu=0;
int Game::display_fps=0;
int Game::display_org=0;
int Game::played_track=-1;
int Game::work_mode=0;
int Game::timer=0;
int Game::syncfail=0;
int Game::sync=0;
int Game::paused=0;
int Game::no_volumes=0;
int Game::volume_access_flags=0;
int Game::progress=0;
int Game::last_progress=0;
int Game::last_volume_progress=0;
int Game::flicker=0;
int Game::failure_detected=0;
int Game::demo_playtype=Game::_UNKNOWN;
int Game::demo_number=0;
char *Game::demo_filename=NULL;
Text Game::demo_text;
#ifdef SHAREWARE
Song Game::mission_song;
#endif
static void progress_text(char *text);
static void progress_start(int range,HINSTANCE instance);
static void progress_stop(void);
static void progress_set(int position);
static void progress(int percent);

// Port: was WinMain; the SDL entry point (main.cpp) calls it with the full command line.
int game_main(char *command_line)
{                             
  static char instance;  // Cwe::init requires a non-null instance handle
  try
  {
    Game::init_all((HINSTANCE)&instance,NULL,command_line,1);
    Game::go();
  }
  catch (TerminateGame)    {}
  catch (Closed)           {DBG_MESSAGE("WinMain() - Closed caught.");}
  catch (TerminateMission) {DBG_MESSAGE("WinMain() - TerminateMission caught.");}
  catch (Failure)          {DBG_MESSAGE("WinMain() - Failure caught.");Game::raise_failure_detection();}
  try
  {
    Comm::allow_assertbox=0;
    Game::quit_all();
  }
  catch (Failure)          {WARNING("WinMain() - Quit procedure failed.");Game::raise_failure_detection();}
  // Release the video context and its C++ ownership state before static
  // destruction. Video::quit is idempotent; the registered Spr::quit callback
  // can still run later. Keep the legacy heap/log alive for static destructors.
  try { Spr::shutdown_video(); }
  catch (Failure) { WARNING("WinMain() - Video quit failed."); Game::raise_failure_detection(); }
  return 0;
}

void Game::keyboard_service(void)
{
  if (KbdStat::chat_request(-1))
  {
    if (NoNet::is_network_mode())
    {
      DBG_CHECK(NoNet::is_network_mode());
      int user=KbdStat::chat_request(-1);
      if (!KbdStat::using_menu(user)&&!KbdStat::using_netmsg(user))
      {
        Chat::talk(1,user);
      }
    }
    else
    {
      MSGTXT(GAMETXT("CHAT_UNAVAIL"),NoNet::get_this_id());
    }
  }
  if (KbdStat::netmsg_request())
  {
    if (!NoNet::is_network_mode())
    {
      MSGTXT(GAMETXT("NETMSG_UNAVAIL"),NoNet::get_this_id());
    }
  }
  else if (KbdStat::last_objective()&&!Menu::in_use()&&!paused)
  {
    if (!NoNet::is_network_mode())
    {
      DBG_CHECK(!NoNet::is_network_mode());
      MManager::add_objective(GAMETXT(GameManager::lastobj));
    }
    else
    {
      MSGTXT(GAMETXT("LASTOBJECTIVE_UNAVAIL"),NoNet::get_this_id());
    }
  }
  else if (KbdStat::restart()&&!Menu::in_use())
  {
    if (!NoNet::is_network_mode())
    {
      DBG_CHECK(!NoNet::is_network_mode());
      Menu::restartmission();
    }
    else
    {
      MSGTXT(GAMETXT("RESTART_UNAVAIL"),NoNet::get_this_id());
    }
  }
  else if (KbdStat::menu_secret_on()&&(SysSet::get(SysSet::CHEATING)||KbdStat::is_demo())&&!Menu::in_use())
  {
    if (!NoNet::is_network_mode())
    {
      DBG_CHECK(!NoNet::is_network_mode());
      Menu::cheat();
    }
  }
  else if (KbdStat::menu_on()&&!KbdStat::using_menu()&&!KbdStat::using_netmsg())
  {
    Menu::options(1);
  }
  else if (KbdStat::quit())
  {
    Menu::quit();
  }
  else if (KbdStat::abort()&&!Menu::in_use())
  {
    if (!NoNet::is_network_mode())
    {
      DBG_CHECK(!NoNet::is_network_mode());
      Menu::abortmission();
    }
    else
    {
      MSGTXT(GAMETXT("ABORT_UNAVAIL"),NoNet::get_this_id());
    }
  }
  else if (KbdStat::test_objective()&&!Menu::in_use()&&!NoNet::is_network_mode())
  {
    GameManager::read_all_text();
  }
  else if (KbdStat::help()&&!Menu::in_use())
  {
    Menu::help();
  }
  else if (KbdStat::controls()&&!Menu::in_use()&&!paused)
  {
    switch (SysSet::get(SysSet::INPUT_DEVICE))
    {
      case 0: SysSet::set(SysSet::INPUT_DEVICE,1);
              MSGTXT(GAMETXT("MOUSE_ON"),NoNet::get_this_id());
              break;
      case 1: SysSet::set(SysSet::INPUT_DEVICE,2);
              MSGTXT(GAMETXT("JOYSTICK_ON"),NoNet::get_this_id());
              break;
      case 2: SysSet::set(SysSet::INPUT_DEVICE,0);
              MSGTXT(GAMETXT("KEYBOARD_ON"),NoNet::get_this_id());
              break;
     default: DBG_CHECK(0);
              break;
    }
  }
  else if (KbdStat::detail_level()&&!Menu::in_use()&&!paused)
  {
    if (SysSet::get(SysSet::DETAIL_LEVEL)) MSGTXT(GAMETXT("DETAIL_LOW"),NoNet::get_this_id());
    else MSGTXT(GAMETXT("DETAIL_HIGH"),NoNet::get_this_id());
    SysSet::set(SysSet::DETAIL_LEVEL,!SysSet::get(SysSet::DETAIL_LEVEL));
  }
  else if (KbdStat::hires()&&Mp::HIRESAVAIL&&!paused)
  {
    if (SysSet::get(SysSet::RESOLUTION)) MSGTXT(GAMETXT("HIRES_OFF"),NoNet::get_this_id());
    else MSGTXT(GAMETXT("HIRES_ON"),NoNet::get_this_id());
    SysSet::set(SysSet::RESOLUTION,!SysSet::get(SysSet::RESOLUTION));
    Pilot::checkpoint();
  }
  else if (KbdStat::gamma_minus()&&!Menu::in_use()&&!paused)
  {
    int curr=SysSet::get(SysSet::GAMMA);
    if (curr>Video::min_gamma)
    {
      SysSet::set(SysSet::GAMMA,curr-1);
      gamma_changed=Mp::METRONQUALITY/2;
    }
  }

  else if (KbdStat::gamma_plus()&&!Menu::in_use()&&!paused)
  {
    int curr=SysSet::get(SysSet::GAMMA);
    if (curr<Video::max_gamma)
    {
      SysSet::set(SysSet::GAMMA,curr+1);
      gamma_changed=Mp::METRONQUALITY/2;
    }
  }
  else if (KbdStat::auto_run()&&!Menu::in_use()&&!paused)
  {
    if (SysSet::get(SysSet::AUTORUN)) MSGTXT(GAMETXT("TURBO_UNLOCKED"),NoNet::get_this_id());
    else MSGTXT(GAMETXT("TURBO_LOCKED"),NoNet::get_this_id());
    SysSet::set(SysSet::AUTORUN,!SysSet::get(SysSet::AUTORUN));
  }
  else if (KbdStat::cheating()&&!NoNet::is_network_mode()&&!Menu::in_use()&&!paused)
  {
    SysSet::set(SysSet::CHEATING,!SysSet::get(SysSet::CHEATING));
    if (SysSet::get(SysSet::CHEATING))
    {
      Sound::st_play(&Mysound::cheat_on);
    }
    else
    {
      Sound::st_play(&Mysound::cheat_off);
    }
  }
  else if (KbdStat::display_fps()&&!Menu::in_use()&&!paused)
  {
    display_fps=!display_fps;
    if (Mp::DEBUG)
    {
      display_sfu=!display_sfu;
    }
  }
  else if (KbdStat::points()&&!Menu::in_use()&&!paused)
  {
    display_org=!display_org;
  }
  if (KbdStat::captscreen_noinfo())
  {
    capt=NODISPINFO;
  }
  else if (KbdStat::captscreen())
  {
    capt=FULL;
  }
  else if (KbdStat::no_wall()&&!NoNet::is_network_mode()&&!Menu::in_use()&&!paused)
  {
    DBG_CHECK(!NoNet::is_network_mode());
    if (NoNet::get_ship()->is_wall_through())
    {
      NoNet::get_ship()->disable_wall_through();
    }
    else
    {
      NoNet::get_ship()->enable_wall_through();
    }
  }
  else
  {
    FOR_ALL_USERS(ID)
    {
      if (KbdStat::make_failure(ID))
      {
        FAILURE2(RegData::DiagnosticFailure,"User %s(%d) deliberately made faiulre.",NoNet::get_player_name(ID),ID);
      }
    }
  }
}

void Game::loop_init(void)
{                                           
  Game::work_mode=OTHER;
  Smooth::mission_start();  // mods: smooth scrolling
  if (KbdStat::is_demo())
  {
    Rand::reinit();
  }
  Rand::unlock();
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage before loading level:");
    Heap::usage(NULL);
  }
  Comm::begin_load_section();
  Game::_clear_flags();
  Game::add_other_progress(0);
  Menu::flush();
  Sound::init();
  Posit::init();
  LowColis::init();
  Kill::init();
  Listmanager::init();
  GameManager::update_params(NoNet::is_network_mode());
  if (Mp::BUILDSPRITESMODE)
  {
    MESSAGE("BUILD_SPRITES Loading sublevel %d in %s level.",gamemanager->get_sublevel(),GameManager::volume);
    MESSAGE("BUILD_SPRITES Used volumes: %s,%s%d.",GameManager::volume,GameManager::volume,gamemanager->get_sublevel());
  }
  char tmp[1024];
  if (Mp::LOADSAMPLE)
    sprintf(tmp,(no_volumes)?"update,%s,%s%d,%s%ds,params":"update,%s,%s%d,%s%ds",GameManager::volume,GameManager::volume,gamemanager->get_sublevel(),GameManager::volume,gamemanager->get_sublevel());
  else
    sprintf(tmp,(no_volumes)?"update,%s,%s%d,params":"update,%s,%s%d",GameManager::volume,GameManager::volume,gamemanager->get_sublevel());

  Game::add_other_progress(10);
  File::access_on(tmp,patch_path,volume_access_flags,&Game::add_volumes_progress);
  Game::add_novolumes_progress(10);
  gamemanager->load_level();
  Spr::load_prologue();
  world=NEW(World(GameManager::volume,gamemanager->get_sublevel(),gamemanager->get_dx(),gamemanager->get_dy()),world_mbn);
  Game::add_other_progress(10);
  Mysprites::back=&world->get_level().sprite[Mysprites::sprnum("back")];
  Game::add_novolumes_progress(10);
  gamemanager->weather(&world->get_level());
  Spr::load_epilogue(0);
  Game::add_other_progress(10);
  View::init();
  Radar::init();
  NoNet::init_resources();
  world->set_current_displayed(NoNet::get_this_id());
  Game::add_novolumes_progress(10);
  NEW(Background,gobjects_mbn);
  NEW(Wall,gobjects_mbn);
  Game::add_other_progress(10);
  MManager::init(10);
  Fade::init();
  ShipFucker::init();
  Link::init();
  Game::add_novolumes_progress(10);
  world->register_builders();
  gamemanager->load_events();
  Game::add_novolumes_progress(10);
  KbdStat::init();
  File::access_off();   
  NetMsg::init();
  Brick::init();
  Splinters::init();
  Game::add_other_progress(10);
  Comm::end_load_section();
  GameManager::init_stuff();
  browser_poll();
  Spr::prepare_gpu_atlas();
  browser_poll();
  reset_sync();
  Fade::start(Fade::ONLYOUT);
  Game::add_end_progress();
  Mysprites::change_pattern();
  Rand::lock();
  SManager::unlock();
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage after loading level:");
    Heap::usage(NULL);
  }
  Display::clear_vga(gamemanager->get_sublevel());
  if (NoNet::is_network_mode())
  {
    draw_net_connect();
  }
  Comm::begin_run_section();
  if (Mp::BUILDSPRITESMODE)
  {
    MESSAGE("BUILD_SPRITES Level loaded successfully - all sprites built.");
    gamemanager->next_level();
    throw TerminateMission();
  }
  if (KbdStat::is_demo())
  {
    Rand::reinit();
  }
  play_song();
}

void Game::loop_quit(void)
{
  Smooth::mission_end();  // mods: smooth scrolling
  Game::work_mode=OTHER;
  Comm::end_run_section();
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage before quiting level:");
    Heap::usage(NULL);
  }
  Rand::unlock();
  Menu::flush();
  GameManager::clear_testing();
  Brick::quit();
  NetMsg::quit();
  KbdStat::done();
  stop_CD();
  Sounds::stop_all();
  Sound::done();
  if (world!=NULL)
  {
    world->cancel_builders();
  }
  Listmanager::quit();
  Link::quit();
  Fade::quit();
  ShipFucker::quit();
  Radar::done();
  NoNet::quit_resources();
  View::quit();
  if (world!=NULL)
  {
    delete world;
    world=NULL;
  }
  Kill::quit();
  LowColis::quit();
  Posit::quit();
  Update::quit();
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage after quiting level:");
    Heap::usage(NULL);
  }
  Rand::lock();
  SManager::unlock();
  Display::clear_vga(9);
}

void Game::main_loop(void)
{
#ifdef FF_BROWSER
  MobileMissionScope mobile_scope;
#endif
  if (Smooth::high_fps_enabled())
  {
    // Presentation owns frame pacing (swap interval or browser rAF). Only the
    // software fallback waits here. Never wait for a tick to be able to draw.
    for (;;)
    {
      Smooth::wait_for_frame();
#ifdef __EMSCRIPTEN__
      const bool profiling=vd_gl_profile_enabled();
      double sim_ms=0;
      if(profiling) vd_gl_profile_begin();
#endif
      int stepped=0;
      // Preserve the Eem handshake and checksum on each consumed tick. Bound
      // catch-up per draw, but never deliberately discard a queued tick here.
      for (int n=0;n<4;++n)
      {
        if (KbdStat::poll_step((unsigned)last_sync(),true)!=1)
          break;
        double step_t0=Smooth::timing_now();
        simulation_step();
        const double elapsed=Smooth::timing_now()-step_t0;
        Smooth::fps_step(elapsed);
#ifdef __EMSCRIPTEN__
        if(profiling) sim_ms+=elapsed*1000;
#endif
        Smooth::fps_note_tick();
        stepped=1;
      }
      if (Smooth::fps_poll_key())
        display_fps=!display_fps;
      #ifdef __EMSCRIPTEN__
      if(profiling) vd_gl_profile_render(sim_ms);
      #endif
      render_frame(stepped);
    }
  }

  // Keep the original batch/one-tick behavior for explicit legacy modes and
  // headless/untimed deterministic tests.
  const bool draw_each_tick=!Eem::untimed&&!Comm::headless;
  do
  {
    int stepped=0;
    for (;;)
    {
      int step;
      do { step=KbdStat::poll_step((unsigned)last_sync()); } while (step<0);
      if (!step)
        break;
      double step_t0=Smooth::now();
      simulation_step();
      Smooth::fps_step(Smooth::now()-step_t0);
      stepped=1;
      Smooth::fps_note_tick();
      if (draw_each_tick)
        break;
    }
    if (Smooth::fps_poll_key())
      display_fps=!display_fps;
    if (!draw_each_tick||stepped)
      render_frame(stepped);
  } while (1);
}

void Game::simulation_step(void)
{
  run_service();
  // Keep the legacy checksum before activation and the post-service pause/menu gate.
  // Preserve DISPLAYING context for legacy builders. Their order relative to View::run is
  // changed in this experiment and must be checked with timed replays and activation traces.
  if (!paused&&(NoNet::is_network_mode()||!Menu::in_use()))
  {
    work_mode=DISPLAYING;
    world->activate_display_layers();
    work_mode=OTHER;
  }
  Smooth::tick_done(!paused && !Menu::in_use());
}

static void prepare_visual_object(Visible *v) { v->prepare_visual(); }

void Game::render_frame(int stepped)
{
#ifdef __EMSCRIPTEN__
  const double prep_start=vd_gl_profile_enabled()?Smooth::timing_now():0;
#endif
  Video::EndRedraw end_redraw;
  Smooth::begin_frame(stepped);
  struct EndVisualFrame { ~EndVisualFrame() { Smooth::end_frame(); } } end_visual_frame;
  View::for_each(prepare_visual_object);
  Radar::prepare_visual();
  double draw_t0=Smooth::timing_now();
  Screen& picture=Display::screen();
  vd_gl_scene_begin_full_frame();
  display_service(picture);
  double draw_t1=Smooth::timing_now();
#ifdef __EMSCRIPTEN__
  if(vd_gl_profile_enabled())
    vd_gl_profile_display((draw_t0-prep_start)*1000,(draw_t1-draw_t0)*1000);
#endif
  Display::copy2vga();
  Smooth::fps_frame(draw_t1-draw_t0);
  Smooth::end_frame();
}

void Game::header_net(void)
{
  Statistics::Net();
}

int Game::header_single(void)
{
  return (Statistics::Single());
}

static int demo_sync_failed=0;  // port: the last demo replay diverged (Eem_demo_sync_failure)

// Port: what ended the mission is handled outside the catch blocks (was in them). The browser's
// Asyncify build can't suspend inside a catch block, and ending a mission shows screens
// (GameManager::end_level), which wait for frames. Code that only the handlers reach is compiled
// into their catch block even when it follows the try statement, so the mission runs in a
// function of its own, which returns what ended it, and Game::play does the rest in its own frame.
// The exceptions carry no data.
enum { by_net_sync, by_demo_sync, by_mission_end, by_game_end, by_close };

#ifdef _MSC_VER
__declspec(noinline)
#else
__attribute__((noinline))
#endif
int Game::play_mission(void)
{
  try
  {
    Game::loop_init();
    Game::main_loop();
  }
  catch (Eem_net_sync_failure)  {return by_net_sync;}
  catch (Eem_demo_sync_failure) {return by_demo_sync;}
  catch (TerminateMission)      {return by_mission_end;}
  catch (TerminateGame)         {return by_game_end;}
  catch (Closed)                {}
  return by_close;  // main_loop only ends with an exception
}

void Game::play(void)
{
  int ended=play_mission();
  if (ended==by_net_sync)
  {
    MESSAGE("NETWORK: Eem network synchronization failure caught.");
    if (!Mp::SYNCFAILABORT)
    {
      FOR_ALL_USERS(ID)
      {
        Statistics::set(ID,0);
      }
      KbdStat::reinitframes();
      Rand::reinit();
      MESSAGE("NETWORK: System reinitialization. Restarting game.");
      Game::loop_quit();
    }
    else
    {
      DBG_CHECK(Mp::DEBUG);
      Myship::dump_debug();
      Rand::dump();
      KbdStat::dump();
      FAILURE("NETWORK: Terminated. Leaving now.");
    }
  }
  else if (ended==by_demo_sync)
  {
    MESSAGE("NETWORK: Eem demo synchronization failure caught.");
    demo_sync_failed=1;  // port: see Game::go
    Game::loop_quit();
  }
  else if (ended==by_mission_end)
  {
    if (!Mp::BUILDSPRITESMODE)
    {
      gamemanager->end_level();
    }
    Game::loop_quit();
  }
  else if (ended==by_game_end)
  {
    Game::loop_quit();
    throw TerminateGame();  // was throw;
  }
  else
  {
    Game::loop_quit();
    throw Closed();  // was throw;
  }
}

void Game::play_demo(void)
{
  Pilot::freeze();
  DemoInfo d;
  unsigned size=sizeof(d);
  int initstatus=1;

  File::access_on("demo",patch_path,Game::get_volume_access_flags());
  if (demo_playtype==PLAY_RANDOM)
  {
    int num=timeGetTime()%demo_text.size("demo_list");
    initstatus=KbdStat::demo_init(KbdStat::PLAY_DEMO,demo_text.string("demo_list",num),(char*)&d,&size);
  }
  else if (demo_playtype==PLAY_FILENAME)
  {
    initstatus=KbdStat::demo_init(KbdStat::PLAY_DEMO,demo_filename,(char*)&d,&size);
  }
  else
  {
    initstatus=KbdStat::demo_init(KbdStat::PLAY_DEMO,NULL,(char*)&d,&size);
  }
  File::access_off();

  if (initstatus)
  {
    if (d.version!=DEMOVERSION)
    {
      MESSAGE("Playing demo failed - different version");
    }
    else
    {
      for (int i=0;i<GameManager::level_descript.size("missions_order");i++)
      {
        if (!strcmpi(d.mission,GameManager::level_descript.string("missions_order",i)))
        {
          GameManager::set_testing();
          Pilot::set_skill(d.skill);
          Pilot::set_level(i);
          play();
        }
      }
      MESSAGE("Playing demo failed - level '%s' not found",d.mission);
    }
  }
  else
  {
    KbdStat::clear_demo_mode();
    MESSAGE("Playing demo failed");
  }
  Pilot::unfreeze();
}

void Game::record_demo(void)
{
  DemoInfo d;
  unsigned size=sizeof(d);
  Pilot::freeze();
  GameManager::set_testing();
  Pilot::set_level(demo_number);
  d.version=Game::DEMOVERSION;
  strncpy(d.mission,GameManager::level_descript.string("missions_order",demo_number),256);
  d.mission[255]='\0';
  d.skill=Pilot::get_skill();
  KbdStat::demo_init(KbdStat::SAVE_DEMO,NULL,(char*)&d,&size);
  play();
  Pilot::unfreeze();
}

void Game::set_demo_properties(int type,char *filename,int numb)
{
  demo_playtype=type;
  switch (type)
  {
     case PLAY_LASTSAVED: demo_filename=NULL;
                          demo_number=0;
                          break;
        case PLAY_RANDOM: demo_filename=NULL;
                          demo_number=0;
                          break;
       case PLAY_VOLNUMB: demo_filename=NULL;
                          demo_number=numb;
                          break;
      case PLAY_FILENAME: demo_filename=filename;
                          demo_number=numb;
                          break;
   case RECORD_LEVELNUMB: demo_filename=filename;
                          demo_number=numb;
                          break;
                 default: DBG_CHECK(0);
                          break;
  }
}

void Game::run_service(void)
{
#ifdef FF_BROWSER
  const int pause_before=paused;
#endif
  Game::work_mode=RUNNING;
  if (!paused&&(!Menu::in_use()||NoNet::is_network_mode()))
  {
    Rand::unlock();
    timer+=KbdStat::time();
    if (Mp::DEBUG)
    {
      sfu_timer-=KbdStat::time();
      if (sfu_timer<=0)
      {
        sfu_timer=5*Mp::METRONQUALITY;
        sfu=Diag::swap_usage();
      }
    }
    if (NoNet::is_network_mode()&&KbdStat::next_view())
    {
      int curr=world->get_current_displayed();
      for (int i=1;i<=NoNet::max_users+1;i++)
      {
        int selected=(curr+i)%(NoNet::max_users+1);
        if (NoNet::check_id(selected))
        {
          world->set_current_displayed(selected);
          break;
        }
      }
    }
    if (gamma_changed>0)
    {
      gamma_changed-=KbdStat::time();
      if (gamma_changed<=0)
      {
        gamma_changed=0;
        MSGTXT(GAMETXT("GAMMA_CHANGED"),NoNet::get_this_id());
      }
    }
    View::flush();
    Radar::clean();
    Kill::run();
    Radar::clean();
    LowColis::clean();
    FOR_ALL_USERS(ID)
    {
      NoNet::get_ship(ID)->go();
    }
    world->get_objects_from_level();
    Listmanager::run_all();
    Radar::compute();
    MManager::run();
    SManager::run();
    Fade::run();
    Debuginfo::run();
    NetMsg::run();
    GameManager::check_restart();
    Rand::lock();
    make_csum();
  }
  if (!NoNet::is_network_mode())
  {
    if (!Menu::in_use()&&!Fade::in_use())
    {
      if (paused)
      {
        if (KbdStat::pause())
        {
          unpause_CD();
          paused=0;
        }
      }
      else
      {
        if (KbdStat::pause())
        {
          paused=NoNet::get_this_id();
          flicker=0;
          pause_CD();
        }
      }
    }
  }
  else
  {
    if (paused)
    {
      if (!NoNet::is_alive(paused)||KbdStat::pause(paused))
      {
        paused=0;
        unpause_CD();
      }
    }
    else
    {
      paused=KbdStat::pause(-1);
      flicker=0;
      if (paused&&(KbdStat::using_menu(paused)||KbdStat::using_netmsg(paused)||Fade::in_use()))
      {
        paused=0;
      }
      if (paused)
      {
        pause_CD();
      }
    }
  }
#ifdef FF_BROWSER
  // Acknowledge the real Pause action after the original single/network pause
  // logic, including any rejection during menus/fades or another player's pause.
  if(Vkey::browser_touch_complete) {
    const int local=NoNet::get_this_id();
    const bool allowed=(!Menu::in_use()&&!NetMsg::in_use()&&!Fade::in_use()) ||
      (NoNet::is_network_mode()&&paused==local);
    ff_mobile_pause_tick(pause_before,paused,local,KbdStat::pause(),allowed);
  }
#endif
  if (screenshot_complete)
  {
    screenshot_complete=false;
    MSGTXT("screenshot made",NoNet::get_this_id());
  }
  keyboard_service();
  Menu::serve();
  if (++flicker>20)
  {
    flicker=0;
  }
  Game::work_mode=OTHER;
}

void Game::display_service(Screen& screen)
{
  Game::work_mode=DISPLAYING;
  screen.debug_origins=display_org;
  int fade_in_use=Fade::in_use(0)||Fade::in_use(world->get_current_displayed());
  const bool world_visible=!Menu::in_use()&&capt!=NODISPINFO;
  int display_nine=world_visible&&!fade_in_use;
  int display_pause=(paused&&!Menu::in_use()&&capt!=NODISPINFO);
  world->display(screen,display_nine);
  VdGlCpuScope profile(VdGlCpuPhase::hud);
  if (display_nine)
  {
    Debuginfo::draw(screen);
    draw_snail(screen);
    MManager::display_system(screen);
    MManager::display_mission(screen);
    if(NoNet::is_network_mode()) NetMsg::draw(screen);
    if (display_fps)
    {
      draw_fps(screen);
    }
    if (display_sfu&&Mp::DEBUG)
    {
      draw_sfu(screen);
    }
  }
  Fade::draw(screen);
  if (paused)
  {
    if (display_pause&&flicker<=10)
    {
      draw_paused(screen);
    }
  }
  Menu::display(screen);
  if (capt!=IDLE)
  {
    screen.capture();
    screenshot_complete=true;
    capt=IDLE;
  }
  if (KbdStat::is_demo()==KbdStat::SAVE_DEMO)
  {
    draw_demorecord(screen);
  }
  else if (KbdStat::is_demo()==KbdStat::PLAY_DEMO)
  {
    draw_demoplay(screen);
  }
  Game::work_mode=OTHER;
}

void Game::draw_snail(Screen &screen)
{
  // Keep the snail visible in parity runs so its sprite path is still tested.
  const int fps=Video::frame_rate;
  const long long animation_tick=(long long)(Smooth::now()*30.0);
  int phs=Mysprites::snail.phases>0?(int)(animation_tick%Mysprites::snail.phases):0;
  if (fps<10)     screen.put(Mp::SX-1,Mp::SY,Mysprites::snail,phs); 
  else if (fps<12) screen.put(Mp::SX-1,Mp::SY,Mysprites::snail,phs,Spr::with_tspsoft,(void*)&tsp);
  else if (fps<14) screen.put(Mp::SX-1,Mp::SY,Mysprites::snail,phs,Spr::with_tsphard,(void*)&tsp);
}

                            
void Game::draw_fps(Screen &screen)
{
  int orgx=screen.ox;
  int orgy=screen.oy;
  screen.origin(0,0);
  char fps[1024];
  sprintf(fps,"%d FPS  %d STEPS",Video::frame_rate,Smooth::fps_steps());  // mods: fps (steps a second)
  int fpssx=Print::get_dx(Print::TFONT,fps)+12;
  int fpssy=Op::DISPINFOINVSY;
  int fpsx=Mp::SX-fpssx-Op::DISPINFOWEAPX+1;
  int fpsy=Op::DISPINFOINVY+Op::DISPINFOINVSY+2;
  int fpsinx=fpssx/2;
  int fpsiny=Op::DISPINFOINVINRECTY;
  Tool& tool=Tools::tool[Tools::DISPINFO];
  const char *tm=Smooth::fps_timing();  // mods: fps, a second line with where the frame goes
  int w2=Print::get_dx(Print::TFONT,(char*)tm)+12;
  if (w2>fpssx)
  {
    fpssx=w2;
    fpsx=Mp::SX-fpssx-Op::DISPINFOWEAPX+1;
    fpsinx=fpssx/2;
  }
  screen.rectangle(tool,fpsx,fpsy,fpssx,fpssy*2);
  Print::print(screen,Print::TFONT,Print::_FLAST,1+fpsx+fpsinx-Print::get_dx(Print::TFONT,fps)/2,fpsy+fpsiny,fps);
  Print::print(screen,Print::TFONT,Print::FINVOVR,fpsx+fpsinx-Print::get_dx(Print::TFONT,fps)/2,fpsy+fpsiny,fps);
  Print::print(screen,Print::TFONT,Print::_FLAST,1+fpsx+fpsinx-Print::get_dx(Print::TFONT,(char*)tm)/2,fpsy+fpssy+fpsiny,(char*)tm);
  Print::print(screen,Print::TFONT,Print::FINVOVR,fpsx+fpsinx-Print::get_dx(Print::TFONT,(char*)tm)/2,fpsy+fpssy+fpsiny,(char*)tm);
  screen.origin(orgx,orgy);
}

void Game::draw_sfu(Screen &screen)
{
  int orgx=screen.ox;
  int orgy=screen.oy;
  screen.origin(0,0);
  char sfu[1024];
  sprintf(sfu,"%3d SFU",Game::sfu);
  int sfusx=41;
  int sfusy=Op::DISPINFOINVSY;
  int sfux=Mp::SX-sfusx-Op::DISPINFOWEAPX+1;
  int sfuy=Op::DISPINFOINVY+Op::DISPINFOINVSY+2+2+Op::DISPINFOINVSY;
  int sfuinx=sfusx/2;
  int sfuiny=Op::DISPINFOINVINRECTY;
  Tool& tool=Tools::tool[Tools::DISPINFO];
  screen.rectangle(tool,sfux,sfuy,sfusx,sfusy);
  Print::print(screen,Print::TFONT,Print::_FLAST,1+sfux+sfuinx-Print::get_dx(Print::TFONT,sfu)/2,sfuy+sfuiny,sfu);
  Print::print(screen,Print::TFONT,Print::FINVOVR,sfux+sfuinx-Print::get_dx(Print::TFONT,sfu)/2,sfuy+sfuiny,sfu);
  screen.origin(orgx,orgy);
}

void Game::draw_paused(Screen &screen)
{
  int orgx=screen.ox;
  int orgy=screen.oy;
  screen.origin(0,0);
  char msg[1024];
  sprintf(msg,(NoNet::is_network_mode())?"game paused by %s":"game paused",NoNet::get_player_name(paused));
  _strupr(msg);
  int posx=Mp::SX/2-Print::get_dx(Print::TFONT,msg)/2;
  int posy=Mp::SY/2-Print::get_dy(Print::TFONT,msg)/2;
  Print::print(screen,Print::TFONT,Print::_FLAST,posx+1,posy,msg);
  Print::print(screen,Print::TFONT,Print::FINVOVR,posx,posy,msg);
  screen.origin(orgx,orgy);
}

void Game::draw_demorecord(Screen &screen)
{
  int orgx=screen.ox;
  int orgy=screen.oy;
  screen.origin(0,0);
  int timesx=121;
  int timesy=Op::DISPINFOINVSY;
  int timex=Mp::SX-timesx-Op::DISPINFOWEAPX;
  int timey=Mp::SY-timesy-Op::DISPINFOWEAPY;
  int timeinx=61;
  int timeiny=Op::DISPINFOINVINRECTY;
  Tool& tool=Tools::tool[Tools::DISPINFO];
  screen.rectangle(tool,timex,timey,timesx,timesy);
  char time[256];
  int timesec=KbdStat::counter()/Mp::METRONQUALITY;
  int timerest=((KbdStat::counter()%Mp::METRONQUALITY)*100)/Mp::METRONQUALITY;
  if (timesec<0)
  {
    timesec=0;
  }
  sprintf(time,(flicker<=10)?"RECORDING DEMO %02d:%02d:%02d.%02d":"               %02d:%02d:%02d.%02d",timesec/3600,(timesec%3600)/60,timesec%60,timerest);
  Print::print(screen,Print::TFONT,Print::_FLAST,1+timex+timeinx-Print::get_dx(Print::TFONT,time)/2,timey+timeiny,time);
  Print::print(screen,Print::TFONT,Print::FINVOVR,timex+timeinx-Print::get_dx(Print::TFONT,time)/2,timey+timeiny,time);
  screen.origin(orgx,orgy);
}

void Game::draw_demoplay(Screen &screen)
{
  if (flicker<=10)
  {
    int orgx=screen.ox;
    int orgy=screen.oy;
    screen.origin(0,0);
    char *msg="DEMO MODE";
    int timesx=Print::get_dx(Print::TFONT,msg);
    int timesy=Print::get_dy(Print::TFONT,msg);
    int timex=(Mp::SX-timesx)/2;
    int timey=(Mp::SY-timesy)/2;
    Print::print(screen,Print::TFONT,Print::_FLAST,1+timex,timey,msg);
    Print::print(screen,Print::TFONT,Print::FINVOVR,timex,timey,msg);
    screen.origin(orgx,orgy);
  }
}

void Game::go(void)
{
  // Port: --demo <name> plays one recorded demo (a name from demo.tdf's demo_list, or ! and the
  // path of a demo file) instead of the title loop, then quits (main.cpp).
  extern const char *demo_argument;
  const char *demo=demo_argument;
  if (demo)
  {
    static char name[_MAX_PATH+1];
    strncpy(name,demo,sizeof(name)-1);
    MESSAGE("playing demo %s",name);
    set_demo_properties(PLAY_FILENAME,name,0);
    play_demo();
    // The exit code tells whether the replay stayed in sync to the end of the recording: 3 if it
    // diverged, 4 if it stopped early (the demo tests).
    unsigned played,blocks;
    Eem::demo_progress(&played,&blocks);
    if (demo_sync_failed)
    {
      MESSAGE("demo %s: out of sync after %u of %u blocks",name,played,blocks);
      Comm::exit_code=3;
    }
    else if ((blocks==0)||(played<blocks))
    {
      MESSAGE("demo %s: stopped after %u of %u blocks",name,played,blocks);
      Comm::exit_code=4;
    }
    else
      MESSAGE("demo %s: in sync to the end (%u blocks)",name,blocks);
    throw TerminateGame();
  }
  if (Mp::BUILDSPRITESMODE)
  {
    while (1)
    {
      play();
    }
  }
  else if (NoNet::is_network_mode())
  {
    while (1)
    {
      NoNet::refresh();
      header_net();
      NoNet::refresh();
      play();
    }
  }
  else
  {
    while (Header::header())
    {
      play_demo();
    }
    while (1)
    {
      switch (header_single())
      {
          case PLAY: play();
                     break;
     case DEMO_PLAY: play_demo();
                     break;
   case DEMO_RECORD: record_demo();
                     break;
      }
    }
  }
}

void Game::make_csum(void)
{
  sync=0;
  if (NoNet::is_network_mode()||KbdStat::is_demo())
  {
    FOR_ALL_USERS(ID)
    {
      Myship *s=NoNet::get_ship(ID);
      sync+=s->get_x();
      sync+=s->get_y();
      sync+=s->get_angle();
      sync+=s->get_life();
      if (NoNet::is_network_mode())
      {
        sync+=Statistics::get(ID);
      }
    }
    sync+=Rand::curr_indx();
    if (Mp::SYNCFAIL)
    {
      DBG_CHECK(Mp::DEBUG);
      Game::syncfail++;
      if (NoNet::get_this_id()==NoNet::get_server_id()&&Game::syncfail>=Mp::METRONQUALITY)
      {
        sync=!sync;
      }
    }
  }
}

void Game::_clear_flags(void)
{
  Game::capt=IDLE;
  screenshot_complete=false;
  Game::gamma_changed=0;
  Game::sfu=0;
  Game::sfu_timer=0;
  Game::display_sfu=0;
  // mods: fps. The counter stays on between missions (was Game::display_fps=0;)
  Game::display_org=0;
  Game::played_track=-1;
  Game::timer=0;
  Game::paused=0;
  Game::progress=0;
  Game::last_progress=0;
  Game::last_volume_progress=0;
  Game::flicker=0;
  Game::failure_detected=0;
  Game::syncfail=0;
  Game::demo_playtype=Game::_UNKNOWN;
  Game::demo_number=0;
  Game::demo_filename=NULL;
}

void Game::init_all(HINSTANCE this_instance, HINSTANCE previous_instance,
                   LPSTR command_line,int window_state)
{
  msvc4_srand(0);  // was srand (compat/msvc4.h)
  progress_start(100,this_instance);
  progress_text("Connecting players");
  Cwe_param cp;
  cp.hinstance=this_instance;
  cp.command_line=command_line;
  cp.icon_handle=LoadIcon(this_instance,MAKEINTRESOURCE(IDI_ICON1));
  cp.class_name="Firefight";
  cp.log_file="Firefght.log";
  Cwe::init(&cp);
  Registry::set_mode(Registry::mode_Machine);
  unsigned tmp_len=sizeof(patch_path_buffer);
  if(Registry::get_string(NULL,"patch",NULL,patch_path_buffer,&tmp_len))
  {
    patch_path=patch_path_buffer;
    char *patch_path_ptr=strrchr(patch_path_buffer,'\\');
    CHECK(patch_path_ptr!=NULL);
    *patch_path_ptr=0;
    MESSAGE("patch path '%s'",patch_path);
  }
  Registry::set_mode(Registry::mode_User);

#ifndef UNPROTECT
  if(GetDriveType(NULL)!=DRIVE_CDROM) FAILURE2(RegData::CopyProtection,"FF must be played from CD-ROM");
#endif
  progress_text("Loading game data");
  Comm::begin_load_section();
  RegData::Init();
  RegData::FromRegistry();
  volume_access_flags=ACCESS_LORES|((RegData::DataToLoad!=RegData::load_Lores)?ACCESS_HIRES:0);
  FastAlloc::init();
  NoNet::init();
  File::access_on("update,global,params",patch_path,volume_access_flags,::progress);
  Mp::init("mainparams");
  Op::init("objectparams");
  demo_text.load("demo");
  KbdStat::debug_init();
  Layout::init();
  no_volumes=!File::volume();
  SysSet::init("syssetdefaults");
  Pilot::init(Mp::BUILDSPRITESMODE);
  Rand::init();
  progress_text("Initializing video engine");
  Spr::load_prologue();
  progress_set(70);
  Statistics::init();
  Video::load_palette("palette");
  Menu::init("title_descript","title_sprite_in","title_sprite_out");
  Print::init("small_letters","small_italic_letters","big_letters","big_italic_letters","print_descript");
  progress_set(80);
  GameManager::start();
  progress_set(90);
  Mysprites::init();
  progress_set(100);
  progress_text("Initializing sound system");
  Mysound::init();
  Tools::init("tools");
  Spr::load_epilogue(0);
  File::access_off();
  init_CD();
  Comm::end_load_section();
  progress_stop();
  Myship::init_debug();
  Handle::init();
  SManager::init();
  gamemanager=NEW(GameManager(NoNet::is_network_mode()),gamemanager_mbn);
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage after init_all():");
    Heap::usage(NULL);
  }
  Video::get_screen()->cls();
  Video::release_screen();
  Video::show_screen();
  if (NoNet::is_network_mode())
  {
    Display::clear_vga(9);
    draw_net_connect();
  }
  NoNet::init_levels();
}

void Game::quit_all(void)
{
  NoNet::quit_levels();
  if (Mp::MEMORYDEBUG)
  {
    Heap::check(FILE_LINE);
    MESSAGE("heap usage before quit_all():");
    Heap::usage(NULL);
  }
  if (Mp::BUILDSPRITESMODE)
  {
    MESSAGE("BUILD_SPRITES Build mode finished.");
  }
  if (gamemanager!=NULL)
  {
    delete gamemanager;
    gamemanager=NULL;
  }
  demo_text.free();
  Statistics::quit();
  Pilot::quit();
  SysSet::quit();
  Tools::quit();
  Mysprites::quit();
  Mysound::quit();
  GameManager::stop();
  Handle::done();
  Menu::done();
  Print::quit();
  NoNet::quit();
  KbdStat::debug_done();
  Myship::quit_debug();
  Rand::quit();
  RegData::ToRegistry();
  RegData::Quit();
#if HI_DEBUG
  if (!Mp::BUILDSPRITESMODE)
  {
    NoQueue_statistics();
    List_statistics();
    View::statistics();
  }
#endif
  FastAlloc::quit();
}

void Game::draw_net_connect(void)
{
  char buf[1024];
  sprintf(buf,"WAITING FOR OTHERS...");
  Screen scr=Display::screen();
  scr.cls(0);
  int posx=10;
  int posy=190-Print::get_dy(Print::TSPRITE,buf);
  Print::print(scr,Print::TSPRITE,Print::FWARNING,posx,posy,buf);
  Display::copy2vga();
}
//PROGRESS
void Game::add_volumes_progress(int percent)
{
  DBG_CHECK(!no_volumes);
  int result=(percent-Game::last_volume_progress)*50/100;
  if (result>0)
  {
    Game::progress+=result;
    DBG_CHECK(Game::progress>=0&&Game::progress<=100);
    if (Game::progress>100)
    {
      Game::progress=100;
    }
    Game::last_volume_progress=percent;
    draw_progress();
  }
}

void Game::add_novolumes_progress(int percent)
{
  if (no_volumes)
  {
    Game::progress+=percent;
    DBG_CHECK(Game::progress>=0&&Game::progress<=100);
    draw_progress();
  }
}

void Game::add_other_progress(int percent)
{
  Game::progress+=percent;
  DBG_CHECK(Game::progress>=0&&Game::progress<=100);
  draw_progress();
}

void Game::add_end_progress(void)
{
  Game::progress=100;
  draw_progress();
}

void Game::draw_progress(void)
{
  if ((Game::last_progress/10)<(Game::progress/10)||Game::progress==0||Game::progress==100)
  {
    Game::last_progress=Game::progress;
    Screen scr=Display::screen();
    Mysprites::put_pattern(scr);
    int levels_numb=GameManager::level_descript.size("Missions_order");
    int curr_level=Pilot::get_level();
    char buf[1024];
    if (Mp::BUILDSPRITESMODE)
    {
      sprintf(buf,"*BUILD SPRITES MODE, PROCESSING %d. of %d LEVELS...",curr_level+1,levels_numb);
    }
    else if (KbdStat::is_demo()==KbdStat::PLAY_DEMO)
    {
      sprintf(buf,"LOADING DEMO...");
    }
    else if (KbdStat::is_demo()==KbdStat::SAVE_DEMO)
    {
      sprintf(buf,"INITIALIZING DEMO RECORDER...");
    }
    else
    {
      sprintf(buf,"LOADING...");
    }
    int totsx=51;
    int totsy=Print::get_dy(Print::TSPRITE,buf);
    int posx=10;
    int posy=190-totsy;
    int sx=4;
    int sy=totsy-2;
    int rect_num=(Game::progress/10);
    DBG_CHECK(rect_num>=0&&rect_num<=10);
    if (rect_num>10)
    {
      rect_num=10;
    }
    scr.rectangle(Print::get_tool(Print::_FLAST),posx,posy,totsx,totsy);
    for (int i=0;i<rect_num;i++)
    {
      scr.rectangle(Print::get_color(Print::FWARNING),posx+1+i*(sx+1),posy+1,sx,sy);
    }
    Print::print(scr,Print::TSPRITE,Print::FWARNING,posx+totsx+4,posy,buf);
    Display::copy2vga();
  }
  browser_poll(); // also service audio when no progress redraw is needed
}

//GAME PROGRESS (API)
// Port: the Win32 progress dialog shown during startup is gone; the stages go to the log, and in
// the browser to the page.
void progress_text (char *text)
{
  MESSAGE("%s",text);
  browser_status(text);
}

void progress_start(int range,HINSTANCE hinstance)
{
  (void)range;
  (void)hinstance;
  Comm::init_info=progress_text;
}

void progress_stop(void)
{
}

void progress_set(int position)
{
  (void)position;
  Comm::process_messages();
}

void progress(int percent)
{
  progress_set(percent*60/100);
}

void Game::play_song(void)
{
#ifndef SHAREWARE
  if (NoNet::is_network_mode())
    play_CD(GameManager::level_descript.value("netsongs",Pilot::get_level()));
  else
    play_CD(GameManager::level_descript.value("songs",Pilot::get_level()));
#else
  if (RegData::UseCD)
  {
    if (NoNet::is_network_mode())
      Game::mission_song.play(Comm::get_file_path(GameManager::level_descript.string("sw_netsongs",Pilot::get_level())));
    else
      Game::mission_song.play(Comm::get_file_path(GameManager::level_descript.string("sw_songs",Pilot::get_level())));
  }
#endif
}
//CD AUDIO SUPPORT
void Game::play_CD(int track,int repeat)
{  
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    DBG_CHECK(CD::tracks>=0);
    if (track!=-1)
    {
      played_track=track;
    }
    else
    {
      switch (CD::tracks)
      {
         case 0: played_track=-1;
                 break;
         case 1: played_track=1;
                 break;
        default: played_track=(timeGetTime()%(CD::tracks-1))+1;
                 break;
      }
    }
    if (played_track>=1&&played_track<=CD::tracks&&CD::tracks>0)
    {
      CD::play(played_track,repeat);
      DBG_MESSAGE("CD audio started, track %d",played_track);
    }
    else
    {
      played_track=-1;
      DBG_MESSAGE("CD playing failed");
    }
  }
#endif
}

void Game::stop_CD(void)
{  
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    if (played_track!=-1)
    {
      CD::stop();
      played_track=-1;
    }
  }
#else
  if (RegData::UseCD)
    Game::mission_song.stop();
#endif
}

void Game::pause_CD(void)
{
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    if (played_track!=-1)
    {
      CD::set_game_paused(true);
    }
  }
#else
  if (RegData::UseCD)
    Game::mission_song.stop();
#endif
}

void Game::unpause_CD(void)
{
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    if (played_track!=-1)
    {
      CD::set_game_paused(false);
    }
  }
#else
  if (RegData::UseCD)
  {
    if (NoNet::is_network_mode())
      Game::mission_song.play(Comm::get_file_path(GameManager::level_descript.string("sw_netsongs",Pilot::get_level())));
    else
      Game::mission_song.play(Comm::get_file_path(GameManager::level_descript.string("sw_songs",Pilot::get_level())));
  }
#endif
}

void Game::init_CD(void)
{
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    CD::init();
  }
#endif
}

void Game::quit_CD(void)
{
#ifndef SHAREWARE
  if (RegData::UseCD)
  {
    CD::stop();
  }
#endif
}


