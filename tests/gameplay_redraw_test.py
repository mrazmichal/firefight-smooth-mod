"""Run the production gameplay display path against controlled drawing stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

class GameplayRedrawTest(unittest.TestCase):
    def test_display(self):
        source=(Path(__file__).resolve().parents[1]/"source/game/game.cpp").read_text()
        start=source.index("void Game::display_service(Screen& screen)")
        display=source[start:source.index("\nvoid Game::draw_snail",start)]
        stubs=r"""
#include <cassert>
#include <stdexcept>
static bool fade=false,menu=false,paused=false,pending=false,fail=false,finish_ok=true;
static int starts=0,finishes=0,aborts=0,world_draws=0,overlays=0;
static bool started=false;
static bool vd_sdl_begin_reconstruction_redraw() {
    ++starts;
    if(!pending) return false;
    assert(!started); started=true; return true;
}
static bool vd_sdl_complete_reconstruction_redraw() {
    assert(started && overlays>0); ++finishes;
    if(!finish_ok) return false;
    started=false; pending=false; return true;
}
static void vd_sdl_abort_reconstruction_redraw() { assert(started); started=false; ++aborts; }
struct Screen { int debug_origins=0; void clear_fine(){} void origin(int,int){} void capture(){} };
struct World {
    int get_current_displayed(){return 1;} int get_x(){return 0;} int get_y(){return 0;}
    void display(Screen&,int,int=0,int=0) { ++world_draws; if(fail) throw std::runtime_error("draw"); }
};
static World instance; static World* world=&instance;
struct Fade { static bool in_use(int){return fade;} static void draw(Screen&){} };
struct Menu { static bool in_use(){return menu;} static void display(Screen&){++overlays;} };
struct Video {
    static bool draw_expanded_world(Screen&,void(*)(Screen&,int,int,void*),void*){return false;}
    static void draw_zoom_hud(Screen&,int,void(*)(Screen&)){}
    static void native_world_input(bool){}
};
struct View { static void run_hud(Screen&){} };
struct Cmd_line { static int get_int(const char*,int d){return d;} };
struct Debuginfo { static void draw(Screen&){} };
struct MManager { static void display(Screen&){} };
struct NetMsg { static void draw(Screen&){} };
struct Mp { static constexpr bool DEBUG=false; };
struct KbdStat { enum {SAVE_DEMO=1,PLAY_DEMO=2}; static int is_demo(){return 0;} };
static bool restart_present_pending=false,restart_gameplay_drawn=false, screenshot_complete=false;
static int display_org=0,display_fps=0,display_sfu=0,flicker=0;
struct Game {
    enum { DISPLAYING,OTHER,IDLE,NODISPINFO };
    static int work_mode,capt;
    static void display_service(Screen&);
    static void draw_snail(Screen&){} static void draw_fps(Screen&){} static void draw_sfu(Screen&){}
    static void draw_paused(Screen&){} static void draw_demorecord(Screen&){} static void draw_demoplay(Screen&){}
};
int Game::work_mode=Game::OTHER, Game::capt=Game::IDLE;
"""
        driver=r"""
int main() {
    Screen screen;
    Game::display_service(screen);
    assert(starts==1 && finishes==0 && aborts==0);
    pending=true;
    fade=true; Game::display_service(screen); fade=false;
    menu=true; Game::display_service(screen); menu=false;
    paused=true; Game::display_service(screen); paused=false;
    Game::capt=Game::NODISPINFO; Game::display_service(screen);
    assert(starts==1 && finishes==0 && pending);
    fail=true;
    try { Game::display_service(screen); assert(false); } catch(const std::runtime_error&) {}
    assert(starts==2 && finishes==0 && aborts==1 && !started && pending);
    fail=false; finish_ok=false; Game::display_service(screen);
    assert(starts==3 && finishes==1 && aborts==2 && pending);
    finish_ok=true; Game::display_service(screen);
    assert(starts==4 && finishes==2 && aborts==2 && !pending && !started);
    assert(world_draws==8 && overlays==7);
}
"""
        with tempfile.TemporaryDirectory() as temp:
            cpp=Path(temp)/"display.cpp"
            exe=Path(temp)/"display"
            cpp.write_text(stubs+display+driver)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
