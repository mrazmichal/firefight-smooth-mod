"""Exercise production indexed acquisition orchestration with ownership stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

class IndexedAcquisitionTest(unittest.TestCase):
    def test_acquisition(self):
        source = (Path(__file__).resolve().parents[1] / "source/engine/1sp/1sp_vdrv.cpp").read_text()
        start = source.index("static void acquire_indexed_backend()")
        helper = source[start:source.index("\n}", start)+2]
        stubs = r"""
#include <cassert>
#include <memory>
#include <stdexcept>
#include <string>
namespace ff_render {
struct Surface { int* storage=nullptr; };
struct GpuBackend {
    bool atlas,batch;
    int begins=0;
    GpuBackend(bool a,bool b):atlas(a),batch(b){}
    void begin(Surface& root,int color) { assert(root.storage && color==0); ++begins; }
};
struct NativeCommandBackend {};
struct ScopedRenderTarget {
    ScopedRenderTarget(Surface& root,GpuBackend& backend) {
        assert(root.storage && backend.begins==1);
    }
};
}
static int token,physical;
static ff_render::Surface indexed_root,native_root;
static std::unique_ptr<ff_render::GpuBackend> indexed_backend;
static std::unique_ptr<ff_render::NativeCommandBackend> native_backend;
static std::unique_ptr<ff_render::ScopedRenderTarget> indexed_binding;
static int width=640,height=400,refreshes=0;
static bool native=false,drawable=true;
struct Cmd_line {
    static int get_int(const char* key,int) { return std::string(key)=="gpu_atlas" || std::string(key)=="gpu_batch"; }
};
#define MESSAGE(...) ((void)0)
static bool native_indexed() { return native; }
static bool refresh_native_target(int w,int h) {
    assert(w==width && h==height && indexed_backend && indexed_root.storage==&token);
    ++refreshes;
    if(!drawable) return false;
    native_root.storage=&physical;
    native_backend=std::make_unique<ff_render::NativeCommandBackend>();
    indexed_backend->begin(indexed_root,0);
    indexed_binding=std::make_unique<ff_render::ScopedRenderTarget>(indexed_root,*indexed_backend);
    return true;
}
"""
        driver = r"""
static void reject() {
    bool caught=false;
    try { acquire_indexed_backend(); } catch(const std::logic_error&) { caught=true; }
    assert(caught);
}
static void retire() {
    indexed_binding.reset(); native_backend.reset(); indexed_backend.reset(); native_root={};
}
int main() {
    reject();
    indexed_root.storage=&token;
    acquire_indexed_backend();
    assert(indexed_backend->atlas && indexed_backend->batch && indexed_backend->begins==1);
    assert(indexed_binding && !native_backend && refreshes==0);
    auto* owner=indexed_backend.get();
    reject();
    assert(indexed_backend.get()==owner && indexed_root.storage==&token);
    retire();
    native_root.storage=&physical;
    reject();
    assert(!indexed_backend);
    native_root={};
    native=true;
    acquire_indexed_backend();
    assert(native_backend && indexed_binding && refreshes==1 && indexed_root.storage==&token);
    retire();
    drawable=false;
    reject();
    assert(!indexed_binding && !native_backend && refreshes==2);
    retire();
}
"""
        with tempfile.TemporaryDirectory() as temp:
            cpp=Path(temp)/"acquire.cpp"
            exe=Path(temp)/"acquire"
            cpp.write_text(stubs+helper+"\n"+driver)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
