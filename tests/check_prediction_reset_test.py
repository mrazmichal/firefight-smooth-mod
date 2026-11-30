"""Isolated regression for actual Smooth reset functions, not a game runtime test.

Compile the production function bodies with minimal stand-ins for unrelated game
types. This catches stale frame transforms and diagnostic samples on teardown.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


class PredictionResetTests(unittest.TestCase):
    def test_reset_bodies(self):
        source = (ROOT / "source/game/smooth.cpp").read_text()
        bodies = "\n".join(function(source, name) for name in (
            "void Smooth::end_frame(void)",
            "void Smooth::restart_visual(void)",
        ))
        harness = r"""
#include <cassert>
struct Visible {};
struct Spot { long long x=0,y=0; };
struct Step { int frame=-1; };
struct ForecastSample { int frame=-1,id=-1; Visible* ship=nullptr; };
struct VisualEntry { Visible* v=nullptr; };
struct Smooth { static void end_frame(); static void restart_visual(); };
int frame_active=0,forecast_heading=-1,blend=0;
double alpha=1,tick_time=0;
Visible* ship_v=nullptr;
Spot ship_fine{},cam{};
constexpr int IDS=4;
Step steps[2],*filling=nullptr;
int live_camera_frame[IDS];
VisualEntry visual[8];
ForecastSample forecast_sample;
void clear_step(Step& s) { s.frame=-1; }
""" + bodies + r"""
void dirty(Visible& ship) {
    frame_active=1; forecast_heading=42; blend=1; alpha=.5;
    ship_v=&ship; ship_fine={123,-456}; cam={-789,321};
}
void assert_frame_reset() {
    assert(!frame_active && forecast_heading==-1 && !ship_v);
    assert(ship_fine.x==0 && ship_fine.y==0 && cam.x==0 && cam.y==0);
    assert(!blend && alpha==1);
}
int main() {
    Visible ship;
    dirty(ship);
    forecast_sample={7,2,&ship};
    Smooth::end_frame();
    assert_frame_reset();
    // Endpoint diagnostics intentionally survive ordinary frame teardown.
    assert(forecast_sample.frame==7 && forecast_sample.ship==&ship);
    Smooth::end_frame();
    assert_frame_reset();
    dirty(ship);
    steps[0].frame=6; steps[1].frame=7; filling=&steps[1];
    for(auto& f:live_camera_frame) f=7;
    for(auto& e:visual) e.v=&ship;
    tick_time=5;
    Smooth::restart_visual();
    assert_frame_reset();
    assert(forecast_sample.frame==-1 && forecast_sample.id==-1 && !forecast_sample.ship);
    assert(steps[0].frame==-1 && steps[1].frame==-1 && !filling && tick_time==0);
    for(auto f:live_camera_frame) assert(f==-1);
    for(auto e:visual) assert(!e.v);
    Smooth::restart_visual();
    assert_frame_reset();
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            cpp = Path(tmp) / "reset.cpp"
            exe = Path(tmp) / "reset"
            cpp.write_text(harness)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17",
                            "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)],
                           check=True)
            subprocess.run([str(exe)], check=True)


    def test_ship_phase_dispatch(self):
        smooth = (ROOT / "source/game/smooth.cpp").read_text()
        myship = (ROOT / "source/game/my.cpp").read_text()
        bodies = "\n".join((
            function(smooth, "int Smooth::ship_phase("),
            function(myship, "int Myship::visual_phase("),
        ))
        harness = r"""
#include "1sp_visual_phase.h"
#include <cassert>
struct Visible {};
struct Mp { static constexpr int TURNQUALITY=256; };
struct Smooth { static int ship_phase(Visible*,int,int,int); };
struct Myship : Visible {
    int get_phase() { return 99; }
    int get_downrange() { return 3; }
    int get_dirs() { return 16; }
    int visual_phase();
};
int frame_active=0,forecast_heading=-1;
Visible* ship_v=nullptr;
""" + bodies + r"""
int main() {
    Myship local, remote;
    ship_v=&local;
    for(int active : {0,1})
        for(int heading=-1;heading<256;++heading)
            for(int dirs : {-1,0,8,16,32,64}) {
                frame_active=active;
                forecast_heading=heading;
                int expected=99;
                if(active && heading>=0 && dirs>0)
                    expected=3+((heading+128/dirs)%256)*dirs/256;
                assert(Smooth::ship_phase(&local,99,3,dirs)==expected);
                assert(Smooth::ship_phase(&remote,99,3,dirs)==99);
            }
    frame_active=1; forecast_heading=255;
    assert(local.visual_phase()==3);
    assert(remote.visual_phase()==99);
    ship_v=nullptr;
    assert(local.visual_phase()==99);
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            cpp = Path(tmp) / "phase.cpp"
            exe = Path(tmp) / "phase"
            cpp.write_text(harness)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17",
                            "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "source/engine/1sp"),
                            str(cpp), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
