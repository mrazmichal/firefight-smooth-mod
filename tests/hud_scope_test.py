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
enum class NativeProjectionScope { hud };
struct NativeCommandBackend {
    int projection=0;
    struct ProjectionScope {
        NativeCommandBackend& b;
        ProjectionScope(NativeCommandBackend& b,NativeProjectionScope,int z):b(b) { assert(!b.projection); b.projection=z; }
        ~ProjectionScope() { b.projection=0; }
    };
};
}
ff_render::NativeCommandBackend backend;
struct CpuSession {
    bool beginWorld(int,int z) { assert(!backend.projection); backend.projection=z; return true; }
    void endWorld() { backend.projection=0; }
} native_cpu_session;
std::vector<int> calls;
int expected_zoom=150;
struct World { int get_current_displayed() { return 2; } } world_value;
World* world=&world_value;
struct Panel {
    int id;
    void draw_object(Screen& s,int plane) {
        assert(plane==9 && s.ox==0 && s.oy==0 && s.fine==0);
        assert(backend.projection==expected_zoom);
        calls.push_back(id);
    }
};
struct Visible { virtual ~Visible()=default; };
struct Myship:Visible {
    int id; Panel panel; Panel* dispinfo=&panel;
    explicit Myship(int i):id(i),panel{i} {}
    void draw_hud(Screen& screen);
};
struct View {
    static constexpr int AFTERSHD=4,NIL=-1;
    inline static bool initialized=true;
    struct Entry { Visible* ptr; int next; };
    inline static Entry space[5];
    inline static int begin[10][5];
    static void run_hud(Screen& screen);
};
struct Video {
    inline static auto* native_backend=&backend;
    inline static Screen last_screen;
    inline static int native_frame_zoom=150;
    static void draw_zoom_hud(Screen& stock,void (*draw)(Screen&));
};
'''
        for path, signature in (
            ('source/game/my.cpp', 'void Myship::draw_hud('),
            ('source/game/view.cpp', 'void View::run_hud('),
            ('source/engine/1sp/1sp_vdrv.cpp', 'void Video::draw_zoom_hud('),
        ):
            source += '\n' + body(path, signature) + '\n'
        source += r'''
int main() {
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
    for(int zoom=101;zoom<=150;++zoom) {
      Video::native_frame_zoom=expected_zoom=zoom;
      for(int x:{-100,0,123}) for(int y:{-77,0,91}) {
        screen.origin(x,y); screen.fine=17; calls.clear();
        Video::draw_zoom_hud(screen,View::run_hud);
        assert((calls==std::vector<int>{2,3}));
        assert(screen.ox==x && screen.oy==y && !screen.fine && !backend.projection);
        try {
            Video::draw_zoom_hud(screen,[](Screen& s) {
                assert(!s.ox && !s.oy && !s.fine && backend.projection==expected_zoom);
                s.origin(42,43); s.fine=9; throw std::runtime_error("test");
            });
            assert(false);
        } catch(const std::runtime_error&) {}
        assert(screen.ox==x && screen.oy==y && !screen.fine && !backend.projection);
      }
    }
    }
    ff_render::ScopedRenderTarget::cpu=false;
    // Reject invalid ownership before touching screen state or invoking a callback.
    auto callback=[](Screen&) { assert(false && "invalid HUD callback executed"); };
    auto rejects=[&](Screen& target,void (*draw)(Screen&)) {
        target.origin(12,-34); target.fine=7; calls.clear();
        bool rejected=false;
        try { Video::draw_zoom_hud(target,draw); }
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
    Video::draw_zoom_hud(screen,View::run_hud);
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


if __name__ == '__main__':
    unittest.main()
