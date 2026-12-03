"""Compile actual HUD orchestration bodies with instrumented minimal collaborators."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def body(path, signature):
    text = (ROOT / path).read_text()
    start = text.index(signature)
    end = text.index('\n}', start) + 2
    return text[start:end]


class HudScopeTest(unittest.TestCase):
    def test_scope_and_order(self):
        source = r'''
#include <cassert>
#include <stdexcept>
#include <vector>
#define DBG_CHECK(x) assert(x)
struct Screen {
    int ox=0, oy=0, fine=0;
    void origin(int x,int y) { ox=x; oy=y; }
    void clear_fine() { fine=0; }
    int render_view() { return 1; }
};
namespace ff_render {
struct ScopedRenderTarget {
    inline static bool owns=true;
    inline static bool cpu=false;
    static bool nativeOwns(int) { return owns && !cpu; }
    static bool nativeCpuOwns(int) { return cpu; }
};
enum class NativeProjectionScope { hud, hudTop, hudBottom };
struct NativeCommandBackend {
    int projection=0;
    bool top=false;
    struct ProjectionScope {
        NativeCommandBackend& b;
        ProjectionScope(NativeCommandBackend& b,NativeProjectionScope scope,int z):b(b) { assert(!b.projection); b.projection=z; b.top=scope==NativeProjectionScope::hudTop; }
        ~ProjectionScope() { b.projection=0; }
    };
};
}
ff_render::NativeCommandBackend backend;
struct CpuSession {
    bool beginWorld(int,int z,ff_render::NativeProjectionScope scope) {
        assert(!backend.projection); backend.projection=z;
        backend.top=scope==ff_render::NativeProjectionScope::hudTop; return true;
    }
    void endWorld() { backend.projection=0; }
} native_cpu_session;
std::vector<int> calls;
int expected_zoom=150;
struct World { int get_current_displayed() { return 2; } } world_value;
World* world=&world_value;
struct Panel {
    int id;
    void draw_panel(Screen& s,bool upper,bool lower) {
        assert(upper!=lower && backend.top==upper && s.ox==0 && s.oy==0 && s.fine==0);
        assert(backend.projection==expected_zoom);
        calls.push_back(id);
    }
};
struct Visible { virtual ~Visible()=default; };
struct Myship:Visible {
    int id; Panel panel; Panel* dispinfo=&panel;
    explicit Myship(int i):id(i),panel{i} {}
    void draw_hud(Screen& screen,bool upper);
};
struct View {
    static constexpr int AFTERSHD=4,NIL=-1;
    inline static bool initialized=true;
    struct Entry { Visible* ptr; int next; };
    inline static Entry space[5];
    inline static int begin[10][5];
    static void run_hud(Screen& screen,bool upper);
};
struct Video {
    inline static auto* native_backend=&backend;
    inline static Screen last_screen;
    inline static int native_frame_zoom=150;
    static void draw_zoom_overlay(Screen& stock,void (*draw)(Screen&),ff_render::NativeProjectionScope projection);
};
'''
        for path, signature in (
            ('source/game/my.cpp', 'void Myship::draw_hud('),
            ('source/game/view.cpp', 'void View::run_hud('),
            ('source/engine/1sp/1sp_vdrv.cpp', 'void Video::draw_zoom_overlay('),
        ):
            source += '\n' + body(path, signature) + '\n'
        source += r'''
int main() {
    using ff_render::NativeProjectionScope;
    void (*draw_upper)(Screen&)=[](Screen& s) { View::run_hud(s,true); };
    void (*draw_lower)(Screen&)=[](Screen& s) { View::run_hud(s,false); };
    Myship other(1), selected(2), selected_again(2);
    selected_again.panel.id=3;
    Visible marker;
    for(auto& plane:View::begin) for(int& i:plane) i=-1;
    View::space[0]={&other,1}; View::space[1]={&marker,2};
    View::space[2]={&selected,-1}; View::space[3]={&selected_again,-1};
    View::begin[9][1]=0; View::begin[9][2]=3;
    auto& screen=Video::last_screen;
    for(bool cpu:{false,true}) {
    ff_render::ScopedRenderTarget::cpu=cpu;
    for(bool upper:{false,true}) {
    const auto projection=upper?NativeProjectionScope::hudTop:NativeProjectionScope::hudBottom;
    for(int zoom=101;zoom<=150;++zoom) {
      Video::native_frame_zoom=expected_zoom=zoom;
      for(int x:{-100,0,123}) for(int y:{-77,0,91}) {
        screen.origin(x,y); screen.fine=17; calls.clear();
        Video::draw_zoom_overlay(screen,upper?draw_upper:draw_lower,projection);
        assert((calls==std::vector<int>{2,3}));
        assert(screen.ox==x && screen.oy==y && !screen.fine && !backend.projection);
        try {
            Video::draw_zoom_overlay(screen,[](Screen& s) {
                assert(!s.ox && !s.oy && !s.fine && backend.projection==expected_zoom);
                s.origin(42,43); s.fine=9; throw std::runtime_error("test");
            },projection);
            assert(false);
        } catch(const std::runtime_error&) {}
        assert(screen.ox==x && screen.oy==y && !screen.fine && !backend.projection);
      }
    }
    }
    }
    ff_render::ScopedRenderTarget::cpu=false;
    // Reject invalid ownership before touching screen state or invoking a callback.
    auto callback=[](Screen&) { assert(false && "invalid HUD callback executed"); };
    auto rejects=[&](Screen& target,void (*draw)(Screen&)) {
        target.origin(12,-34); target.fine=7; calls.clear();
        bool rejected=false;
        try { Video::draw_zoom_overlay(target,draw,NativeProjectionScope::hudTop); }
        catch(const std::logic_error&) { rejected=true; }
        assert(rejected && "invalid HUD scope accepted");
        assert(target.ox==12 && target.oy==-34 && target.fine==7);
        assert(!backend.projection && calls.empty());
    };
    Video::native_backend=nullptr;
    rejects(screen,callback);
    Video::native_backend=&backend;
    Screen foreign;
    rejects(foreign,callback);
    rejects(screen,nullptr);
    ff_render::ScopedRenderTarget::owns=false;
    rejects(screen,callback);
    ff_render::ScopedRenderTarget::owns=true;
    // A valid pass after every rejection still works.
    Video::draw_zoom_overlay(screen,draw_upper,NativeProjectionScope::hudTop);
    assert((calls==std::vector<int>{2,3}));
    assert(screen.ox==12 && screen.oy==-34 && !screen.fine && !backend.projection);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'hud.cpp'
            exe = Path(tmp) / 'hud'
            src.write_text(source)
            subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            str(src), '-o', str(exe)], check=True, timeout=30)
            subprocess.run([str(exe)], check=True, timeout=10)


class ZoomBuildingTest(unittest.TestCase):
    def test_expanded_buildings_keep_order_and_leave_normal_view_alone(self):
        source = r'''
#include <cassert>
#include <cstring>
#include <vector>
#define DBG_CHECK(x) assert(x)
#define HI_DEBUG 0
#define NIL -1
#define KILLME return;
#define strcmpi std::strcmp
struct Screen { void origin(int,int) {} void clear_fine() {} };
struct World {
    struct Level {
        const char* type[5]={"destroy_6","destroy_8_sekret1","destroy_1","destroy_5","destroy6_sekret"};
        struct Sprite { const char* name; } sprite[3]={{"SB4"},{"PALMA"},{"BECZKA"}};
    } level;
    const char* name="gray";
    int get_x(){return 0;} int get_y(){return 0;}
    Level& get_level(){return level;} const char* get_name(){return name;}
} world_value;
World* world=&world_value;
struct GameManager { int sublevel=1; int get_sublevel(){return sublevel;} } manager;
GameManager* gamemanager=&manager;
struct Cmd_line {
    static inline int enabled=1;
    static int get_int(const char*,int){return enabled;}
};
struct NoNet {static inline bool linked=false; static bool is_network_mode(){return linked;} };
struct Parameters { enum {DESTROY=1}; int is_object=DESTROY,disp_type=1,action=0,blocked=0; };
struct LevImp {
    static inline Parameters parameters;
    static inline int action[1]={0};
    static Parameters* get_parameters(int){return &parameters;}
};
std::vector<int> draws;
struct Visible {
    int id;
    explicit Visible(int i):id(i) {}
    virtual void draw_object(Screen&,int){draws.push_back(id);}
    bool is_in(int){return false;}
    bool is_visible(){return false;}
};
struct Shadow:Visible {
    using Visible::Visible;
    void draw_shadow(Screen&,int){draws.push_back(-id);}
};
struct Destroy:Shadow {
    using Shadow::Shadow;
    struct Record { int type=0,special=0,link=0,sprite=0; } record;
    Record* lobject=&record;
    int life=1,blocked=0,object_mission=0,to_return=1,level_num=0;
    int plane=4,global_time=0,updates=0;
    struct Smoke { void kill() {} } *smoke=nullptr;
    int get_life(){return life;}
    bool zoom_building_visible();
    void run();
};
struct KbdStat { static int time(){return 33;} };
struct Mp { static constexpr int BEYONDTIME=3000; };
namespace Smooth { void view_object(Screen&,Visible*,int,int,int) {} }
'''
        source += body('source/game/view.h', 'class View\n') + ';\n'
        view = (ROOT / 'source/game/view.cpp').read_text()
        source += view[view.index('int View::max_used='):view.index('// Only the ship panel')]
        source += body('source/game/view.cpp', 'void View::flush(') + '\n'
        source += body('source/game/neutral.cpp', 'bool Destroy::zoom_building_visible(')
        neutral = (ROOT / 'source/game/neutral.cpp').read_text()
        start = neutral.index('void Destroy::run(')
        source += neutral[start:neutral.index('  time+=', start)] + '  ++updates;\n}\n'
        source += r'''
int main() {
    Screen screen;
    Destroy a(1), b(3), secret(9), linked(8);
    secret.record.type=1;
    linked.record.link=2;
    Visible normal(2);
    View::init();
    a.run();
    assert(a.global_time==-33 && a.updates==0);
    View::add(&normal,4,View::BUILD);
    View::add_zoom_building(&b,4);
    View::add_zoom_building(&secret,4);
    View::add_zoom_building(&linked,4);
    View::run(screen,4);
    assert((draws==std::vector<int>{2}));
    draws.clear();
    View::run(screen,4,true);
    assert((draws==std::vector<int>{3,2,1}));
    draws.clear();
    b.life=0;
    View::run(screen,4,true);
    assert((draws==std::vector<int>{2,1}));
    draws.clear();
    View::flush();
    View::add(&a,4,View::BUILD);
    View::run(screen,4,true);
    assert((draws==std::vector<int>{1}));
    draws.clear();
    View::flush();
    NoNet::linked=true;
    View::add_zoom_building(&a,4);
    NoNet::linked=false;
    View::run(screen,4,true);
    assert(draws.empty());
    world_value.name="green";
    manager.sublevel=6;
    Destroy palm(5), barrel(6), secretBarrel(7);
    palm.record.type=2; palm.record.sprite=1;
    barrel.record.type=3; barrel.record.sprite=2;
    secretBarrel.record.type=4; secretBarrel.record.sprite=2;
    View::add_zoom_building(&palm,4);
    View::add_zoom_building(&barrel,4);
    View::add_zoom_building(&secretBarrel,4);
    View::run(screen,4,true);
    assert((draws==std::vector<int>{6,5}));
    draws.clear();
    View::flush();
    manager.sublevel=5;
    View::add_zoom_building(&palm,4);
    View::run(screen,4,true);
    assert(draws.empty());
    View::quit();
    world_value.name="gray";
    manager.sublevel=1;
    Cmd_line::enabled=0;
    View::init();
    a.global_time=0;
    a.run();
    assert(a.global_time==-33 && a.updates==0);
    View::run(screen,4,true);
    assert(draws.empty());
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'zoom_building.cpp'
            exe = Path(tmp) / 'zoom_building'
            src.write_text(source)
            subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            str(src), '-o', str(exe)], check=True, timeout=30)
            subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
