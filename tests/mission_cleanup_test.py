"""Compile the real mission boundary functions with instrumented engine stubs.

This checks C++ control flow and cleanup ordering, not SDL or WebGL runtime behavior.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

def function_source(source, signature):
    start = source.index(signature)
    end = source.index("\n}\n", start)
    return source[start:end + 2]

class MissionCleanupTest(unittest.TestCase):
    def test_real_mission_boundary(self):
        source = (ROOT / "source/game/game.cpp").read_text()
        functions = "\n".join(function_source(source, name) for name in (
            "void Game::loop_quit(void)", "int Game::play_mission(void)"))
        stubs = r"""
#include <cassert>
#include <string>
#include <vector>
#include <initializer_list>
static std::vector<std::string> calls;
static bool lost=false;
static int scenario=0;
static int display_clears=0;
struct Failure { int code; };
struct Eem_net_sync_failure {};
struct Eem_demo_sync_failure {};
struct TerminateMission {};
struct TerminateGame {};
struct Closed {};
enum { OTHER, by_net_sync, by_demo_sync, by_mission_end, by_game_end, by_close };
struct Game {
    static int work_mode;
    static void loop_init();
    static void main_loop();
    static void loop_quit();
    static int play_mission();
};
int Game::work_mode=0;
struct Smooth { static int in_main_loop; static void mission_end() { calls.push_back("smooth"); } };
int Smooth::in_main_loop=1;
struct Comm { static void end_run_section() { calls.push_back("end_run"); } };
struct Mp { static constexpr bool MEMORYDEBUG=false; };
struct Heap { static void check(int) {} static void usage(void*) {} };
#define FILE_LINE 0
#define MESSAGE(...) ((void)0)
struct Rand {
    static void unlock() { calls.push_back("rng_unlock"); }
    static void lock() { calls.push_back("rng_lock"); }
};
#define SERVICE(type, method) struct type { static void method() { calls.push_back(#type); } };
SERVICE(Menu, flush)
SERVICE(GameManager, clear_testing)
SERVICE(Brick, quit)
SERVICE(NetMsg, quit)
SERVICE(KbdStat, done)
SERVICE(Sounds, stop_all)
SERVICE(Sound, done)
SERVICE(Listmanager, quit)
SERVICE(Link, quit)
SERVICE(Fade, quit)
SERVICE(ShipFucker, quit)
SERVICE(Radar, done)
SERVICE(NoNet, quit_resources)
SERVICE(View, quit)
SERVICE(Kill, quit)
SERVICE(LowColis, quit)
SERVICE(Posit, quit)
SERVICE(Update, quit)
SERVICE(SManager, unlock)
void stop_CD() { calls.push_back("cd"); }
struct World {
    void cancel_builders() { calls.push_back("builders"); }
    ~World() { calls.push_back("world"); }
};
static World* world=nullptr;
struct Display { static void clear_vga(int color) {
    assert(!lost && color==9); ++display_clears; calls.push_back("display");
} };
bool browser_gl_context_lost() { return lost; }
void Game::loop_init() {
    if(scenario==1) throw Failure{17};
    world=new World;
}
void Game::main_loop() {
    if(scenario==2) throw Closed{};
    if(scenario==3) throw Eem_net_sync_failure{};
    if(scenario==4) throw Eem_demo_sync_failure{};
    if(scenario==5) throw TerminateMission{};
    if(scenario==6) throw TerminateGame{};
    throw Failure{17};
}
"""
        driver = r"""
static void reset(bool context_lost, int next) {
    assert(!world);
    calls.clear(); lost=context_lost; scenario=next; display_clears=0;
    Smooth::in_main_loop=1;
}
static void expect_failure() {
    try { Game::play_mission(); assert(false); }
    catch(const Failure& failure) { assert(failure.code==17); }
}
int main() {
    reset(true,0);
    expect_failure();
    assert(!world && !Smooth::in_main_loop && !display_clears);
    const std::vector<std::string> expected={
        "smooth","end_run","rng_unlock","Menu","GameManager","Brick","NetMsg",
        "KbdStat","cd","Sounds","Sound","builders","Listmanager","Link","Fade",
        "ShipFucker","Radar","NoNet","View","world","Kill","LowColis","Posit",
        "Update","rng_lock","SManager"};
    assert(calls==expected);
    for(bool loss : {false,true}) {
        reset(loss,1);
        expect_failure();
        assert(calls.empty() && !world && Smooth::in_main_loop==1);
    }
    reset(false,0);
    expect_failure();
    assert(calls.empty() && world && Smooth::in_main_loop==1);
    Game::loop_quit();
    assert(!world && display_clears==1 && calls.back()=="display");
    const int results[]={by_close,by_net_sync,by_demo_sync,by_mission_end,by_game_end};
    for(int i=2;i<=6;++i) {
        reset(false,i);
        assert(Game::play_mission()==results[i-2]);
        assert(calls.empty() && world);
        Game::loop_quit();
        assert(!world && display_clears==1);
    }
}
"""
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            cpp = path / "mission.cpp"
            exe = path / "mission"
            cpp.write_text(stubs + functions + driver)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17",
                            "-Wall", "-Wextra", "-Werror", "-O1", "-g",
                            "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            str(cpp), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    unittest.main()
