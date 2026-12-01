"""Exercise production frame telemetry with a deterministic clock and engine stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from frame_trace import parse

ROOT = Path(__file__).resolve().parents[1]

def extract(source, start, end):
    begin = source.index(start)
    return source[begin:source.index(end, begin)]

class FrameTraceProducerTest(unittest.TestCase):
    def test_production_trace(self):
        source = (ROOT / "source/game/game.cpp").read_text()
        state = extract(source, "static bool frame_trace_enabled", "// Armed only")
        reset = extract(source, 'frame_trace_enabled=Cmd_line::get_int("frame_trace",0)!=0;', "  if (KbdStat::is_demo())")
        step = extract(source, "const double step_elapsed=Smooth::now()-step_t0;", "      stepped=1;")
        render = extract(source, "void Game::render_frame(int stepped)", "\nvoid Game::header_net")
        stubs = r"""
#include <cassert>
#include <cstdio>
static double clock_value=1;
static bool enabled=true;
static int tick=0, draws=0, presents=0, begins=0, ends=0;
static int fps_steps=0, fps_frames=0;
static bool restart_present_pending=false, restart_gameplay_drawn=false;
static bool lost=false, paused=false, menu=false, fade=false;
static int capt=0, recoveries=0;
enum { IDLE=0 };
static bool browser_gl_context_lost() { return lost; }
static bool present_recovery=false;
static void vd_sdl_set_gameplay_present_recovery(bool eligible) { present_recovery=eligible; }
struct Menu { static bool in_use(){return menu;} };
struct Fade { static bool in_use(int){return fade;} };
struct World { int get_current_displayed(){return 1;} };
static World instance; static World* world=&instance;
static void vd_sdl_prepare_gameplay_reconstruction(bool eligible) {
    assert(begins==ends);
    if(eligible) ++recoveries;
}
struct Cmd_line {
    static int get_int(const char*, int) { return enabled; }
};
struct Smooth {
    static double now() { return clock_value; }
    static void begin_frame(int) { ++begins; }
    static void end_frame() { ++ends; }
    static void fps_step(double) { ++fps_steps; }
    static void fps_frame(double) { ++fps_frames; }
    static double weather_fraction() { return .25; }
};
struct View { static void for_each(void (*)(int)) { clock_value+=.001; } };
static void prepare_visual_object(int) {}
struct Radar { static void prepare_visual() { clock_value+=.001; } };
struct Video { static double t_convert, t_present; };
double Video::t_convert=10, Video::t_present=20;
struct Display {
    static int screen() { return 0; }
    static void copy2vga() {
        assert(present_recovery==(!paused && capt==IDLE && !menu && !fade));
        ++presents; Video::t_convert+=.002; Video::t_present+=.004;
        clock_value+=.006;
    }
};
static void display_service(int) { ++draws; clock_value+=.003; }
static unsigned vd_sdl_indexed_submission_serial() { return presents; }
struct KbdStat { static int local_frame() { return tick; } };
struct Game { static void render_frame(int); };
#define MESSAGE(...) ((void)0)
"""
        driver = r"""
int main() {
    start_mission();
    consume_tick(.002);
    consume_tick(.003);
    Game::render_frame(1);
    clock_value+=.009;
    Game::render_frame(0);
    consume_tick(.004);
    Game::render_frame(1);
    start_mission();
    Game::render_frame(0);
    enabled=false;
    start_mission();
    consume_tick(.005);
    Game::render_frame(1);
    assert(draws==5 && presents==5 && begins==5 && ends==5);
    assert(fps_steps==4 && fps_frames==5);
    assert(frame_trace_seq==0 && frame_trace_ticks==0);
    assert(recoveries==0);
    lost=true; paused=true; Game::render_frame(0); paused=false;
    menu=true; Game::render_frame(0); menu=false;
    fade=true; Game::render_frame(0); fade=false;
    capt=1; Game::render_frame(0); capt=IDLE;
    assert(recoveries==0);
    Game::render_frame(0);
    assert(recoveries==1 && !present_recovery);
}
"""
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            cpp = path / "trace.cpp"
            exe = path / "trace"
            cpp.write_text(stubs + state + "\nvoid start_mission() {" + reset
                           + "}\nvoid consume_tick(double elapsed) {"
                           + " double step_t0=clock_value; clock_value+=elapsed; ++tick;"
                           + step + "}\n" + render + driver)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17",
                            "-Wall", "-Wextra", "-Werror", "-O1", "-g",
                            "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            str(cpp), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
        missions = parse(result.stdout)
        self.assertEqual([len(m) for m in missions], [3, 1])
        rows = missions[0]
        self.assertEqual([r["tick"] for r in rows], [2, 2, 3])
        self.assertEqual([r["ticks"] for r in rows], [2, 0, 1])
        for row, expected in zip(rows, (5, 0, 4)):
            self.assertAlmostEqual(row["step_ms"], expected)
            self.assertAlmostEqual(row["draw_ms"], 5)
            self.assertAlmostEqual(row["convert_ms"], 2)
            self.assertAlmostEqual(row["present_ms"], 4)
            self.assertEqual(row["alpha"], .25)
        self.assertAlmostEqual(rows[1]["interval_ms"], 20)
        self.assertAlmostEqual(rows[2]["interval_ms"], 15)
        self.assertEqual(missions[1][0]["interval_ms"], 0)
        self.assertEqual(missions[1][0]["ticks"], 0)

if __name__ == "__main__":
    unittest.main()
