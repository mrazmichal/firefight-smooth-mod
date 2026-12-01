"""Exercise production detached forecast orchestration with value-only motion stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class ForecastTest(unittest.TestCase):
    def test_detached_forecast(self):
        source = (ROOT / "source/game/my.cpp").read_text()
        start = source.index("// Copy only the value-only motion bases")
        forecast = source[start:source.index("void Myship::go", start)]
        stubs = r"""
#include <cassert>
struct Posit {
    long long x=100*65536LL,y=200*65536LL;
    long long get_fine_x() const { return x; }
    long long get_fine_y() const { return y; }
};
struct Turn : virtual Posit {
protected:
    int angle=10,turn_speed=1;
    void set_turn_speed(int v) { turn_speed=v; }
    void turn_left() { angle-=turn_speed; }
    void turn_right() { angle+=turn_speed; }
    int get_angle(int,int) { return 20; }
    void turn_point(int,int) { angle=20; }
};
struct Move : Turn {
protected:
    int vx=100,vy=-50,max_speed=1,strafe_speed=1;
    void set_max_speed(int v) { max_speed=v; }
    void set_strafe_speed(int v) { strafe_speed=v; }
    void strafe_left() { vy-=strafe_speed; }
    void strafe_right() { vy+=strafe_speed; }
    void faster() { vx+=max_speed; }
    void faster(int) { vx+=max_speed; }
    void rear_faster() { vx-=max_speed; }
    void update_speed() {}
    void auto_brake() { vx/=2; vy/=2; }
};
struct NoNet { static int get_this_id() { return 1; } };
struct SysSet {
    enum { INPUT_DEVICE,AUTORUN };
    static inline int device=0,autorun=0;
    static int get(int k) { return k==INPUT_DEVICE?device:autorun; }
};
struct RegData {
    enum { ctl_TurboShift,ctl_StrafeShift,ctl_MoveLeft,ctl_MoveRight,
           ctl_StrafeLeft,ctl_StrafeRight,ctl_MoveForward,ctl_MoveBack,ctl_GotoMouse };
    struct Bindings { int VKeys[9]; };
    static inline Bindings Controls={{0,1,2,3,4,5,6,7,8}};
};
struct Vkey {
    static inline bool keys[9]={};
    static int live_is(int code) { return keys[code]; }
};
struct Op {
    enum { MYSHIPTURBOMAXSPEED=8,MYSHIPTURBOSTRAFESPEED=6,MYSHIPTURBOTURNSPEED=4 };
    struct Params { int max_speed,strafe_speed,turn_speed; };
    static inline Params myship={2,3,1};
};
struct Mouse { static void live_xy(int* x,int* y) { *x=50; *y=60; } };
struct World {
    int get_x(int) { return 10; }
    int get_y(int) { return 20; }
    int get_sx() { return 320; }
    int get_sy() { return 200; }
};
static World world_value;
static World* world=&world_value;
struct KbdStat { static int time() { return 33; } };
struct Catch { int dx=7,dy=-9; };
struct Myship : Move {
    enum { USER,TURBO,OTHER };
    int mode=USER,shake_time=0,id=1;
    bool alive=true;
    Catch camera;
    Catch* scrcatch=&camera;
    bool is_alive() { return alive; }
    bool predict_visual(long long&,long long&,long long&,long long&,int&);
    void unchanged() {
        assert(x==100*65536LL && y==200*65536LL);
        assert(vx==100 && vy==-50 && angle==10);
        assert(max_speed==1 && strafe_speed==1 && turn_speed==1);
        assert(camera.dx==7 && camera.dy==-9);
    }
};
"""
        driver = r"""
int main() {
    Myship ship;
    long long px=0,py=0,cx=0,cy=0;
    int heading=0;
    auto check=[&](int vx,int vy,int a) {
        assert(ship.predict_visual(px,py,cx,cy,heading));
        assert(px==ship.get_fine_x()+vx*33LL);
        assert(py==ship.get_fine_y()+vy*33LL);
        assert(cx==px-160*65536LL+7 && cy==py-100*65536LL-9);
        assert(heading==a);
        ship.unchanged();
    };
    check(50,-25,10);
    Vkey::keys[RegData::ctl_MoveForward]=true;
    Vkey::keys[RegData::ctl_MoveLeft]=true;
    check(102,-50,9);
    Vkey::keys[RegData::ctl_TurboShift]=true;
    check(116,-50,6);
    Vkey::keys[RegData::ctl_StrafeShift]=true;
    check(116,-56,10);
    assert(Vkey::keys[RegData::ctl_MoveForward] && Vkey::keys[RegData::ctl_TurboShift]);
    for(auto& key:Vkey::keys) key=false;
    Vkey::keys[RegData::ctl_MoveBack]=true;
    check(98,-50,10);
    Vkey::keys[RegData::ctl_MoveBack]=false;
    SysSet::device=1; Vkey::keys[RegData::ctl_GotoMouse]=true;
    check(102,-50,20);
    auto reject=[&]() {
        px=1; py=2; cx=3; cy=4; heading=5;
        assert(!ship.predict_visual(px,py,cx,cy,heading));
        assert(px==1 && py==2 && cx==3 && cy==4 && heading==5);
        ship.unchanged();
    };
    ship.mode=Myship::OTHER; reject(); ship.mode=Myship::USER;
    ship.shake_time=1; reject(); ship.shake_time=0;
    ship.alive=false; reject(); ship.alive=true;
    ship.id=2; reject(); ship.id=1;
    SysSet::device=2; reject();
}
"""
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            cpp=path/"forecast.cpp"
            exe=path/"forecast"
            cpp.write_text(stubs+forecast+driver)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
