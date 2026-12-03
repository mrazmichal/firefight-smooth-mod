#include "headers.h"
#include "1sp_viewport.h"

// SDL presentation submission evidence; the private device header is not part of 1cw.h.
extern unsigned long vd_sdl_presentation_submission_serial(void);
extern const char* vd_sdl_presentation_submission_backend(void);
extern void vd_sdl_begin_gameplay_redraw();
extern void vd_sdl_end_gameplay_redraw() noexcept;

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
// Armed only by an opt-in in-place restart after recreation completes.
static bool restart_present_pending=false;
static bool restart_gameplay_drawn=false;
// Logical extents of the world actually drawn for the pending restart submission.
static struct RestartWorldExtent {
  int base_w=0,base_h=0,world_w=0,world_h=0;
} restart_world_extent;
// Opt-in presentation-only lifecycle trace; reset for every full mission.
static bool lifecycle_trace=false;
static bool presentation_camera_trace=false;
static bool mission_transition_test=false;
static int lifecycle_presented_state=-1;
static int lifecycle_drawn_state=-1;
void restart_trace_arm_present() { restart_present_pending=true; }
// Opt-in parity harness: keep real-time HUD/audio telemetry out of frame comparisons.
static bool deterministic_replay_visuals=false;
static unsigned replay_visual_ticks=0;
static bool replay_sync_trace=false;
// General opt-in uses the same checksum publication as the replay diagnostic.
static bool simulation_trace_enabled=false;
static unsigned replay_sync_tick=0;
static bool simulation_state_trace_enabled=false;
static bool simulation_state_trace_updated=false;
static unsigned long simulation_state_tick=0;
static uint32_t authoritative_state_hash(unsigned& active)
{
  uint32_t hash=2166136261u;
  auto add=[&](uint32_t v) {
    for(unsigned i=0;i<4;++i) { hash^=(v>>(i*8))&255u; hash*=16777619u; }
  };
  add(Rand::curr_indx());
  FOR_ALL_USERS(ID)
  {
    Myship* ship=NoNet::get_ship(ID);
    add(ID);
    add(ship!=NULL);
    if(!ship) continue;
    add(ship->get_fine_x()); add(ship->get_fine_y());
    add(ship->get_angle()); add(ship->get_life());
    add(world->get_x(ID)); add(world->get_y(ID));
    User* user=ship->get_user();
    add(user->get_weap_in_use());
    for(int i=0;i<User::weap_num;++i) add(user->get_weap_ammo(i));
    for(int i=User::MEDIKIT;i<User::_LAST;++i) add(user->item_numb(User::Invent(i)));
  }
  Level& level=world->get_level();
  add(level.size);
  active=0;
  for(int i=1;i<level.size;++i) {
    const Lobject& o=level[i];
    add(o.active);
    if(!o.active) continue;
    ++active;
    add(o.status); add(o.x); add(o.y); add(o.type); add(o.phase); add(o.sprite);
  }
  return hash;
}

// Validation-only wrapper: observe the same authoritative fields as STATETRACE.
// Check even a rejected forecast; the detached calculation must be read-only.
bool Game::checked_prediction(Myship& ship,long long& px,long long& py,
                              long long& cx,long long& cy,int& heading)
{
  const auto frame=KbdStat::local_frame();
  const auto rng=Rand::curr_indx();
  const auto tick=replay_sync_tick;
  const auto state_tick=simulation_state_tick;
  const auto checksum=sync;
  unsigned active_before=0,active_after=0;
  const auto before=authoritative_state_hash(active_before);
  const bool predicted=ship.predict_visual(px,py,cx,cy,heading);
  const auto after=authoritative_state_hash(active_after);
  if(before!=after || active_before!=active_after ||
     frame!=KbdStat::local_frame() || rng!=Rand::curr_indx() ||
     tick!=replay_sync_tick || state_tick!=simulation_state_tick || checksum!=sync)
    FAILURE("Prediction changed authoritative state");
  if(predicted)
    MESSAGE("PREDICTSTATE unchanged frame=%d",frame);
  return predicted;
}

static void trace_authoritative_state()
{
  unsigned active=0;
  const uint32_t hash=authoritative_state_hash(active);
  fprintf(stdout,"STATETRACE %lu %u %u\n",++simulation_state_tick,(unsigned)hash,active);
  fflush(stdout);
}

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
  lifecycle_trace=Cmd_line::get_int("lifecycle_trace",0)==1;
  presentation_camera_trace=Cmd_line::get_int("camera_present_trace",0)==1 && !Comm::headless;
  lifecycle_presented_state=-1;
  lifecycle_drawn_state=-1;
  if(lifecycle_trace) MESSAGE("LIFECYCLETRACE mission-begin %d",Pilot::get_level());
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
  if(lifecycle_trace) MESSAGE("LIFECYCLETRACE mission-end %d",Pilot::get_level());
  lifecycle_trace=false;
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
  // Diagnostic only: skip mission frames without bypassing the tick/activation path.
  const int render_every=(int)Cmd_line::get_int("mission_render_every",1);
  unsigned batches=0;
  const bool irregular_render=render_every==-1;
  static const unsigned irregular_gaps[]={1,3,2,7,1,4,9,2};
  unsigned irregular_index=0,irregular_left=1;
  // Opt-in one-shot lifecycle diagnostic, never active in demos or multiplayer.
  const int restart_test_tick=Cmd_line::get_int("restart_test_tick",0);
  const bool restart_test_death=Cmd_line::get_int("restart_test_death",0)==1;
  const bool restart_test_trace=Cmd_line::get_int("restart_trace",0)==1;
  bool restart_test_requested=false;
  unsigned mission_ticks=0;
  // Measure real timed gameplay only; never count synthetic replay frames.
  const bool cadence_trace=Cmd_line::get_int("cadence_trace",0)==1 &&
    !Eem::untimed && !Comm::headless && !KbdStat::is_demo() &&
    !NoNet::is_network_mode() && render_every==1;
  double cadence_start=0;
  unsigned long cadence_frames=0;
  unsigned cadence_ticks=0, cadence_between=0;
  bool cadence_active=false;
  auto cadence_eligible=[&]() {
    return !paused && !Menu::in_use() && !Fade::in_use() &&
      !gamemanager->get_restart();
  };
  do
  {
    int stepped=0;
    for (;;)
    {
      Smooth::in_main_loop=1;
      int step;
      do
      {
        if (render_every==1&&KbdStat::between_steps()&&Smooth::frame_due())
          step=0;
        else
          step=KbdStat::poll_step((unsigned)last_sync());
      } while (step<0);
      Smooth::in_main_loop=0;
      if (!step)
        break;
      double step_t0=Smooth::now();
      if(restart_test_trace && restart_test_tick>0 && !restart_test_requested &&
         !NoNet::is_network_mode() && !KbdStat::is_demo() && !paused &&
         !Menu::in_use() && !Fade::in_use() && !gamemanager->get_restart() &&
         ++mission_ticks>=unsigned(restart_test_tick)) {
        if (mission_transition_test)
        {
          // Wait for a real gameplay submission rather than substituting a restart.
          if (lifecycle_presented_state==0)
          {
            MESSAGE("MISSIONTRANSITIONTRACE end-request %d",Pilot::get_level());
            throw TerminateMission();
          }
        }
        else
        {
          Myship* ship=NoNet::get_ship(NoNet::get_this_id());
          if(!restart_test_death || (ship && ship->is_alive())) {
            restart_test_requested=true;
            if(restart_test_death) {
              MESSAGE("RESTARTTRACE test-death %d",KbdStat::local_frame());
              ship->get_user()->decrease_life(ship->get_life());
            } else {
              MESSAGE("RESTARTTRACE test-request %d",KbdStat::local_frame());
              gamemanager->set_restart(GameManager::RESTART);
            }
          }
        }
      }
      if(cadence_trace && cadence_active && !cadence_eligible())
        cadence_active=false;
      simulation_step();
      if(cadence_trace && cadence_active) {
        if(cadence_eligible()) ++cadence_ticks;
        else cadence_active=false;
      }
      Smooth::fps_step(Smooth::now()-step_t0);
      stepped=1;
      Smooth::fps_note_tick();
    }
    if (Smooth::fps_poll_key())
      display_fps=!display_fps;
    bool draw=render_every==1||(render_every>1&&++batches%(unsigned)render_every==0);
    if(irregular_render && stepped && --irregular_left==0) {
      draw=true;
      irregular_index=(irregular_index+1)%(sizeof(irregular_gaps)/sizeof(irregular_gaps[0]));
      irregular_left=irregular_gaps[irregular_index];
    }
    if(draw)
    {
      const auto cadence_before=cadence_trace?vd_sdl_presentation_submission_serial():0UL;
      render_frame(stepped);
      if(cadence_trace) {
        const double now=Smooth::now();
        const auto serial=vd_sdl_presentation_submission_serial();
        if(!cadence_eligible()) cadence_active=false;
        else if(!cadence_active) {
          cadence_start=now;
          cadence_frames=serial;
          cadence_ticks=cadence_between=0;
          cadence_active=true;
        } else {
          if(!stepped && serial!=cadence_before) ++cadence_between;
          if(now-cadence_start>=5.0) {
            MESSAGE("CADENCETRACE ms=%lu frames=%lu ticks=%u between=%u backend=%s",
              (unsigned long)((now-cadence_start)*1000.0),
              serial-cadence_frames,cadence_ticks,cadence_between,
              (char*)vd_sdl_presentation_submission_backend());
            cadence_start=now;
            cadence_frames=serial;
            cadence_ticks=cadence_between=0;
          }
        }
      }
      // Explicit replay-only visual probe. Exercise the no-step render path
      // once per rendered tick without polling input or advancing simulation.
      if (stepped && render_every==1 && Eem::untimed && !Comm::headless &&
          Smooth::interpolated_frames_enabled() &&
          Cmd_line::get_int("replay_interpolation_probe",0) &&
          Cmd_line::get_int("replay_visual_clock",0) &&
          Cmd_line::get_int("fast",0) && Cmd_line::get_int("sos_none",0))
      {
        // The probe must not consume input or mutate authoritative state.
        const auto frame=KbdStat::local_frame();
        const auto rng=Rand::curr_indx();
        const auto tick=replay_sync_tick;
        unsigned active_before=0,active_after=0;
        const auto state=authoritative_state_hash(active_before);
        render_frame(0);
        const auto after=authoritative_state_hash(active_after);
        if(KbdStat::local_frame()!=frame || Rand::curr_indx()!=rng ||
           replay_sync_tick!=tick || after!=state || active_after!=active_before)
          FAILURE("Replay midpoint render changed authoritative state");
      }
    }
  } while (1);
}

void Game::simulation_step(void)
{
  simulation_state_trace_updated=false;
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
  // Preserve the established demo trace cadence. In live play, sample only
  // actual updates (not paused/menu service calls), after display activation.
  if(simulation_state_trace_enabled && (KbdStat::is_demo() || simulation_state_trace_updated))
    trace_authoritative_state();
  Smooth::tick_done();
}

static void prepare_visual_object(Visible *v) { v->prepare_visual(); }

void Game::render_frame(int stepped)
{
  // A full world draw is a safe recovery boundary; an arbitrary UI draw is not.
  vd_sdl_begin_gameplay_redraw();
  struct EndRedraw { ~EndRedraw() { vd_sdl_end_gameplay_redraw(); } } end_redraw;
  Smooth::begin_frame(stepped);
  struct EndVisualFrame { ~EndVisualFrame() { Smooth::end_frame(); } } end_visual_frame;
  View::for_each(prepare_visual_object);
  Radar::prepare_visual();
  double draw_t0=Smooth::now();
  restart_gameplay_drawn=false;
  restart_world_extent={};
  lifecycle_drawn_state=-1;
  struct NativeFrameGuard {
    bool bound;
    bool presented=false;
    ~NativeFrameGuard() { if(bound) Video::end_native_frame(presented); }
  };
  Screen& picture=Display::screen();
  NativeFrameGuard native{Video::begin_native_frame(picture,world->get_cls_color())};
  display_service(picture);
  double draw_t1=Smooth::now();
  const auto submission_before=vd_sdl_presentation_submission_serial();
  const bool trace_submission=presentation_camera_trace && lifecycle_drawn_state==0;
  const int presented_tick=trace_submission?KbdStat::local_frame():0;
  const double presented_alpha=trace_submission?Smooth::weather_fraction():1.0;
  Display::copy2vga();
  if(native.bound) {
    Video::end_native_frame(vd_sdl_presentation_submission_serial()!=submission_before);
    native.bound=false;
  }
  if(trace_submission) {
    const auto submission_after=vd_sdl_presentation_submission_serial();
    // Only certify a single completed submission from this world draw.
    if(submission_after-submission_before==1UL)
      MESSAGE("CAMERAPRESENTTRACE serial=%lu tick=%d alpha=%.6f time=%.6f backend=%s",
        submission_after,presented_tick,presented_alpha,Smooth::now(),
        (char*)vd_sdl_presentation_submission_backend());
  }
  Smooth::fps_frame(draw_t1-draw_t0);
  Smooth::end_frame();
  if(lifecycle_trace && lifecycle_drawn_state>=0 &&
     lifecycle_drawn_state!=lifecycle_presented_state &&
     vd_sdl_presentation_submission_serial()!=submission_before) {
    lifecycle_presented_state=lifecycle_drawn_state;
    const char* state=lifecycle_drawn_state==2?"menu":lifecycle_drawn_state==1?"paused":"gameplay";
    MESSAGE("LIFECYCLETRACE %s-present %d",state,Pilot::get_level());
    if(lifecycle_drawn_state==0)
      MESSAGE("LIFECYCLEBACKENDTRACE gameplay backend=%s",
        (char*)vd_sdl_presentation_submission_backend());
    if(mission_transition_test && lifecycle_drawn_state==0)
      MESSAGE("MISSIONTRANSITIONTRACE gameplay-present %d backend=%s",
        Pilot::get_level(),(char*)vd_sdl_presentation_submission_backend());
  }
  if(restart_present_pending && restart_gameplay_drawn &&
     vd_sdl_presentation_submission_serial()!=submission_before) {
    restart_present_pending=false;
    MESSAGE("RESTARTTRACE gameplay-present %d backend=%s base=%dx%d world=%dx%d",KbdStat::local_frame(),
      (char*)vd_sdl_presentation_submission_backend(),
      restart_world_extent.base_w,restart_world_extent.base_h,
      restart_world_extent.world_w,restart_world_extent.world_h);
  }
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
  Video::restore_legacy_frame();
  Smooth::in_main_loop=0;  // mods: smooth scrolling (an exception can leave KbdStat::run)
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
  Game::work_mode=RUNNING;
  if (!paused&&(!Menu::in_use()||NoNet::is_network_mode()))
  {
    Rand::unlock();
    timer+=KbdStat::time();
    if (deterministic_replay_visuals)
    {
      // Advance only with the authoritative mission update, never on presentation.
      const unsigned before=replay_visual_ticks++;
      const unsigned frequency=Eem::get_frequency();
      Sounds::advance_test_clock((unsigned)((1000ull*replay_visual_ticks)/frequency-
                                            (1000ull*before)/frequency));
    }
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
    simulation_state_trace_updated=simulation_state_trace_enabled;
    if (simulation_trace_enabled || (replay_sync_trace&&KbdStat::is_demo()))
    {
      // Observe the existing checksum boundary, without advancing RNG.
      // Local single-player sync is deliberately zero; use STATETRACE for
      // its selected state hash (which also includes RNG).
      fprintf(stdout,"FF_SYNC tick=%u rng=%u checksum=%d\n",
              ++replay_sync_tick,(unsigned)Rand::curr_indx(),sync);
      fflush(stdout);
    }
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
  restart_gameplay_drawn=restart_present_pending && display_nine && !paused;
  if(restart_gameplay_drawn)
    restart_world_extent={screen.sx,screen.sy,screen.sx,screen.sy};
  if((lifecycle_trace || presentation_camera_trace) && !fade_in_use && capt!=NODISPINFO)
    lifecycle_drawn_state=Menu::in_use()?2:paused?1:0;
  // Keep the mission zoom while the screen-space fade bars uncover the world.
  const bool expanded=world_visible && Video::draw_expanded_world(screen,
    [](Screen& target,int extra_x,int extra_y,void* context) {
      // Test-only guard: compare within the render pass, not just at ticks.
      if(Cmd_line::get_int("gpu_zoom_replay_test",0)==1 &&
         Cmd_line::get_int("simulation_state_trace",0)==1 && KbdStat::is_demo()) {
        const auto frame=KbdStat::local_frame();
        const auto rng=Rand::curr_indx();
        const auto tick=replay_sync_tick;
        unsigned active_before=0,active_after=0;
        const auto before=authoritative_state_hash(active_before);
        world->display(target,*static_cast<int*>(context),extra_x,extra_y);
        const auto after=authoritative_state_hash(active_after);
        if(before!=after || active_before!=active_after ||
           frame!=KbdStat::local_frame() || rng!=Rand::curr_indx() ||
           tick!=replay_sync_tick)
          FAILURE("Expanded world render changed authoritative state");
        static bool reported=false;
        if(!reported) {
          reported=true;
          MESSAGE("ZOOMTRACE expanded state guard passed");
        }
      } else {
        world->display(target,*static_cast<int*>(context),extra_x,extra_y);
      }
      if(restart_gameplay_drawn) {
        restart_world_extent.world_w=target.sx;
        restart_world_extent.world_h=target.sy;
      }
    },&display_nine);
  using ff_render::NativeProjectionScope;
  const auto draw_overlay=[&](void (*draw)(Screen&),NativeProjectionScope projection) {
    if(expanded) Video::draw_zoom_overlay(screen,draw,projection);
    else draw(screen);
  };
  if(!expanded)
    world->display(screen,display_nine);
  else {
    // Restore the same logical camera origin that World::display leaves on
    // the legacy Screen. HUD is composed after the expanded world scope.
    screen.clear_fine();
    screen.origin(-world->get_x(),-world->get_y());
    if(display_nine) {
      draw_overlay([](Screen& target) { View::run_hud(target,true); },NativeProjectionScope::hudTop);
      if(NoNet::is_network_mode())
        draw_overlay([](Screen& target) { View::run_hud(target,false); },NativeProjectionScope::hudBottom);
    }
  }
  Video::native_world_input(expanded && display_nine && !paused);
  if (display_nine)
  {
    Debuginfo::draw(screen);
    draw_overlay(draw_snail,NativeProjectionScope::hudBottomRight);
    draw_overlay(MManager::display_system,NativeProjectionScope::hudTop);
    if(expanded) {
      draw_overlay([](Screen& target) { MManager::display_mission(target,MManager::MissionText::portrait); },
                   NativeProjectionScope::hudBottomLeft);
      draw_overlay([](Screen& target) { MManager::display_mission(target,MManager::MissionText::centered); },
                   NativeProjectionScope::hudBottom);
    } else {
      MManager::display_mission(screen);
    }
    if(NoNet::is_network_mode()) draw_overlay(NetMsg::draw,NativeProjectionScope::hudBottom);
    if (display_fps)
    {
      draw_overlay(draw_fps,NativeProjectionScope::hudTop);
    }
    if (display_sfu&&Mp::DEBUG)
    {
      draw_overlay(draw_sfu,NativeProjectionScope::hudTop);
    }
  }
  Fade::draw(screen);
  if (paused)
  {
    if (display_pause&&flicker<=10)
    {
      draw_overlay(draw_paused,NativeProjectionScope::hud);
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
    draw_overlay(draw_demorecord,NativeProjectionScope::hudBottomRight);
  }
  else if (KbdStat::is_demo()==KbdStat::PLAY_DEMO)
  {
    draw_overlay(draw_demoplay,NativeProjectionScope::hud);
  }
  Game::work_mode=OTHER;
}

void Game::draw_snail(Screen &screen)
{
  // Keep the snail visible in parity runs so its sprite path is still tested.
  const int fps=deterministic_replay_visuals?9:Video::frame_rate;
  const long long animation_tick=deterministic_replay_visuals?replay_visual_ticks:(long long)(Smooth::now()*30.0);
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
  // Explicit diagnostic: enter the first single-player mission without title/menu input.
  // Keep the pilot frozen for this run, including exception/quit paths.
  if (Cmd_line::get_int("restart_test_autostart",0)==1 &&
      Cmd_line::get_int("restart_trace",0)==1 &&
      Cmd_line::get_int("restart_test_tick",0)>0 &&
      !Mp::BUILDSPRITESMODE && !NoNet::is_network_mode())
  {
    Pilot::freeze();
    Pilot::set_level(0);
    // Only the explicit, timed local diagnostic can schedule a second mission.
    mission_transition_test=Cmd_line::get_int("mission_transition_test",0)==1 &&
      Cmd_line::get_int("lifecycle_trace",0)==1 && !Eem::untimed && !Comm::headless &&
      !KbdStat::is_demo() && GameManager::level_descript.size("missions_order")>1;
    MESSAGE("RESTARTTRACE autostart");
    play();
    // After normal mission teardown, load a different mission in this process.
    if (mission_transition_test)
    {
      Pilot::set_level(1);
      play();
    }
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
  restart_present_pending=false;
  restart_gameplay_drawn=false;
  restart_world_extent={};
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
  replay_sync_trace=Cmd_line::get_int("replay_sync_trace",0)!=0;
  simulation_trace_enabled=Cmd_line::get_int("simulation_trace",0)!=0;
  simulation_state_trace_updated=false;
  replay_sync_tick=0;
  simulation_state_tick=0;
  simulation_state_trace_enabled=Cmd_line::get_int("simulation_state_trace",0)!=0;
  deterministic_replay_visuals=Cmd_line::get_int("replay_visual_clock",0)!=0;
  if (deterministic_replay_visuals)
  {
    CHECK(Cmd_line::get_int("fast",0)&&Cmd_line::get_int("sos_none",0));
    Sounds::enable_test_clock();
    replay_visual_ticks=0;
  }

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
      CD::stop();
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
      CD::play(played_track);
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


