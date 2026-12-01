"""Check the real low-level restoration helper with instrumented GL ownership stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class GlRestoreTest(unittest.TestCase):
    def test_restore_boundary(self):
        source = (ROOT / "source/engine/1sp/1sp_gl.cpp").read_text()
        start = source.index("bool vd_gl_restore_presentation(const unsigned *argb)")
        helper = source[start:source.index("\n}", start)+2]
        start = source.index("void vd_gl_abandon_generation()")
        abandon = source[start:source.index("\n}", start)+2]
        stubs = r"""
#include <cassert>
#include <memory>
#include <vector>
static int wrapper;
static int* context=&wrapper;
static bool scene_active=false, lost=false, rebuild_ok=true;
static unsigned generation=1;
static int scene_draw_program=1,scene_present_program=2,scene_effect_program=3,atlas_batch_program=4;
static int palette=5,vao=6,program=7,image=8,sprite_program=9;
static int tex_w=320,tex_h=200,palette_valid=1;
static std::vector<int> calls;
static unsigned authoritative[256]={0x123456};
static bool upload_ok=true;
constexpr int GL_NO_ERROR=0;
struct { int GetError() { return upload_ok?0:1; } } gl;
static void vd_gl_palette(const unsigned* p) {
    assert(context==&wrapper && program==10 && !palette_valid);
    assert(p==authoritative && p[0]==0x123456);
    calls.push_back(5); palette_valid=1;
}
struct Cache {
    bool abandoned=false;
    void abandon() { assert(!context); abandoned=true; calls.push_back(1); }
    ~Cache() { assert(abandoned); }
};
static std::unique_ptr<Cache> packed_assets;
struct Assets { void abandon() { assert(!context); calls.push_back(2); } };
static Assets assets;
static Assets& asset_cache() { return assets; }
static bool vd_gl_context_lost() { return lost; }
static void vd_gl_scene_free() {
    assert(!context); calls.push_back(3); ++generation; scene_active=false;
}
static int rebuild_presentation() {
    assert(context==&wrapper);
    assert(!packed_assets);
    assert(!scene_draw_program && !scene_present_program && !scene_effect_program && !atlas_batch_program);
    assert(!palette && !vao && !program && !image && !sprite_program);
    assert(!tex_w && !tex_h && !palette_valid);
    calls.push_back(4);
    if(!rebuild_ok) { context=nullptr; return 0; }
    program=10;
    return 1;
}
"""
        driver = r"""
int main() {
    packed_assets=std::make_unique<Cache>();
    assert(!vd_gl_restore_presentation(nullptr));
    context=nullptr;
    assert(!vd_gl_restore_presentation(authoritative));
    context=&wrapper; lost=true;
    assert(!vd_gl_restore_presentation(authoritative));
    lost=false; scene_active=true;
    assert(!vd_gl_restore_presentation(authoritative));
    assert(calls.empty() && generation==1 && packed_assets && program==7);
    // A lost active scene must be invalidated before owners are released.
    lost=true;
    vd_gl_abandon_generation();
    assert((calls==std::vector<int>{1,2,3}));
    assert(context==&wrapper && generation==2 && !scene_active);
    assert(!program && !palette && !palette_valid && !packed_assets);
    calls.clear();
    assert(!vd_gl_restore_presentation(authoritative));
    assert(calls.empty());
    lost=false;
    assert(vd_gl_restore_presentation(authoritative));
    assert((calls==std::vector<int>{2,3,4,5}));
    assert(generation==3 && program==10 && palette_valid);
    calls.clear(); upload_ok=false;
    assert(!vd_gl_restore_presentation(authoritative));
    assert((calls==std::vector<int>{2,3,4,5}));
    assert(generation==4 && !palette_valid);
    calls.clear(); rebuild_ok=false;
    assert(!vd_gl_restore_presentation(authoritative));
    assert((calls==std::vector<int>{2,3,4}));
    assert(generation==5 && !context && !palette_valid);
    calls.clear();
    assert(!vd_gl_restore_presentation(authoritative));
    assert(calls.empty());
}
"""
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            cpp=path/"restore.cpp"
            exe=path/"restore"
            cpp.write_text(stubs+abandon+"\n"+helper+"\n"+driver)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
