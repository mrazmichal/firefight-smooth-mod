"""Compile the actual live-input accessors against controlled SDL state."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ENGINE = ROOT / "source/engine/1ee"

def extract(filename, start):
    source = (ENGINE / filename).read_text()
    i = source.index(start)
    return source[i:source.index("\n}", i)+2]

class LiveInputTest(unittest.TestCase):
    def test_read_only_accessors(self):
        stubs = r"""
#include <cassert>
#include <cstddef>
#include "1ee_mouse_geometry.h"
using Uint8=unsigned char;
static bool focused=true, initialized=true;
static Uint8 keys[8]={};
static int count=8;
static bool missing_keys=false;
static unsigned buttons=0;
static void* SDL_GetKeyboardFocus() { return focused?keys:nullptr; }
static const Uint8* SDL_GetKeyboardState(int* n) { *n=count; return missing_keys?nullptr:keys; }
static unsigned SDL_GetMouseState(int*,int*) { return buttons; }
enum { SDL_BUTTON_LEFT=1, SDL_BUTTON_MIDDLE=2, SDL_BUTTON_RIGHT=3 };
#define SDL_BUTTON(x) (1u<<((x)-1))
struct Kbd { static int live_scan(unsigned char); };
struct Mouse {
    struct Rect { int left,top,right,bottom; };
    static inline Rect cr{10,20,650,420};
    static inline Rect* clip_rect=&cr;
    static inline int pointer_x=330,pointer_y=220,screen_sx=320,screen_sy=200;
    static void live_xy(int*,int*);
};
struct Vkey {
    enum { dev_Kbd=1,dev_Mouse=2,dev_Joy=3 };
    struct Item { int device; unsigned char scan,parallel_scan; };
    static inline Item bindings[]={{0,0,0},{1,0x4b,0x1e},{2,1,0},{2,2,0},
                                   {2,3,0},{3,1,0},{2,4,0}};
    static inline auto array=&bindings;
    static inline int quantity=7;
    static int is_initialized() { return initialized; }
    static int live_is(int);
};
"""
        # Keep the actual production scan mapping; assign unique fake SDL indices.
        source = (ENGINE / "1ee_kbrd.cpp").read_text()
        start = source.index("static const struct { SDL_Scancode sdl;")
        table = source[start:source.index("};",start)+2]
        import re
        names = list(dict.fromkeys(re.findall(r"SDL_SCANCODE_[A-Z0-9_]+",table)))
        # Only selected scan codes are in the mock keyboard's reported range.
        preferred = ["SDL_SCANCODE_LEFT","SDL_SCANCODE_KP_4","SDL_SCANCODE_A"]
        order = preferred + [n for n in names if n not in preferred]
        enum = "enum SDL_Scancode {"+",".join(order)+"};\n"
        driver = r"""
int main() {
    assert(!Vkey::live_is(1));
    keys[SDL_SCANCODE_LEFT]=1;
    assert(Kbd::live_scan(0x4b) && Kbd::live_scan(0xcb));
    assert(Vkey::live_is(1));
    keys[SDL_SCANCODE_LEFT]=0; keys[SDL_SCANCODE_KP_4]=1;
    assert(Vkey::live_is(1));
    keys[SDL_SCANCODE_KP_4]=0; keys[SDL_SCANCODE_A]=1;
    assert(Vkey::live_is(1));
    count=2; assert(!Vkey::live_is(1)); count=8;
    missing_keys=true; assert(!Vkey::live_is(1)); missing_keys=false;
    for(int button=1;button<=3;++button) {
        buttons=SDL_BUTTON(button);
        for(int code=2;code<=4;++code) assert(!!Vkey::live_is(code)==(code==button+1));
    }
    assert(!Vkey::live_is(0) && !Vkey::live_is(-1) && !Vkey::live_is(7));
    assert(!Vkey::live_is(5) && !Vkey::live_is(6));
    focused=false; assert(!Vkey::live_is(1) && !Vkey::live_is(4));
    focused=true; initialized=false; assert(!Vkey::live_is(1));
    initialized=true;
    int x,y;
    Mouse::live_xy(&x,&y); assert(x==160 && y==100);
    Mouse::pointer_x=-5; Mouse::pointer_y=999;
    Mouse::live_xy(&x,&y); assert(x==0 && y==199);
    assert(Mouse::pointer_x==-5 && Mouse::pointer_y==999);
    Mouse::clip_rect=nullptr;
    Mouse::live_xy(&x,&y); assert(x==0 && y==0);
    assert(keys[SDL_SCANCODE_A]==1 && buttons==SDL_BUTTON(3));
}
"""
        code=stubs+enum+table+"\n"+extract("1ee_kbrd.cpp","int Kbd::live_scan(")+"\n"+extract("1ee_mous.cpp","void Mouse::live_xy(")+"\n"+extract("1ee_virt.cpp","int Vkey::live_is(")+driver
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            cpp=path/"input.cpp"
            exe=path/"input"
            cpp.write_text(code)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            "-I",str(ENGINE),str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
