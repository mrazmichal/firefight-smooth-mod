"""Exercise production reconstruction entry guards with instrumented ownership stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

class ReconstructionGuardTest(unittest.TestCase):
    def test_production_guards(self):
        root=Path(__file__).resolve().parents[1]
        source=(root/"source/engine/1sp/1sp_vdrv.cpp").read_text()
        start=source.index("static ff_render::ReconstructionGate reconstruction_gate;")
        retire=source[start:source.index("\nstatic void check_browser_gl_loss()",start)]
        start=source.index("bool vd_sdl_begin_reconstruction_redraw()")
        begin=source[start:source.index("\n}",start)+2]
        start=source.index("bool vd_sdl_complete_reconstruction_redraw()")
        complete=source[start:source.index("\n}",start)+2]
        start=source.index("void    VD_sdl::present (void)")
        guard=source[start:source.index("  if((!sdl_texture",start)]
        tail_start=source.index("  // In a browser the frame shows only",start)
        tail=source[tail_start:source.index("\n}",tail_start)+2]
        tail=tail.replace("check_browser_gl_loss();", "check_browser_gl_loss_after_yield();")
        stubs=r"""
#include "1sp_context_loss.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
static unsigned long long generation=1;
static int retire_calls=0, abandon_calls=0, checks=0, submissions=0, resets=0, invalidations=0;
static int gl_on=1, clears=0;
static unsigned indexed_submission_serial=0;
static bool indexed_submitted=true, yield_lost=false;
struct Cmd_line {
    static int value;
    static int get_int(const char*,int) { return value; }
};
int Cmd_line::value=0;
static void browser_next_frame() { if(yield_lost) throw std::logic_error("loss during yield"); }
static bool browser_gl_context_lost() { return yield_lost; }
static bool clear_ok=true, bound=true, active=true;
static bool vd_gl_scene_active() { return active; }
struct Owner { void reset() { assert(retire_calls+abandon_calls>0); ++resets; } explicit operator bool() const { return bound; } };
static int vd_gl_scene_clear(unsigned color) { assert(color==0); ++clears; return clear_ok; }
static Owner indexed_binding,native_backend,indexed_backend;
struct Storage { void invalidateGpu() { assert(resets==3*(retire_calls+abandon_calls)); ++invalidations; } };
struct Root { Storage* storage=nullptr; };
namespace ff_render { using SurfaceView=Root; }
static Storage physical,logical;
static Root native_root{&physical},indexed_root{&logical};
static void vd_gl_quit_lost() { ++retire_calls; ++generation; }
static void vd_gl_abandon_generation() { ++abandon_calls; ++generation; }
static unsigned long long vd_gl_scene_generation() { return generation; }
static void check_browser_gl_loss() { ++checks; }
static void check_browser_gl_loss_after_yield() { assert(!yield_lost); }
struct VD_sdl { void present(); bool try_gameplay_reconstruction() { assert(false); return false; } };
"""
        driver=r"""
int main() {
    VD_sdl device;
    assert(!vd_sdl_context_recovery_enabled());
    Cmd_line::value=1;
#ifdef FF_GPU_CONTEXT_RECOVERY_TEST
    assert(vd_sdl_context_recovery_enabled());
#else
    assert(!vd_sdl_context_recovery_enabled());
#endif
    Cmd_line::value=2;
    assert(!vd_sdl_context_recovery_enabled());
    Cmd_line::value=0;
    device.present();
    assert(submissions==1 && checks==1);
    retire_browser_gl();
    assert(retire_calls==1 && generation==2 && resets==3 && invalidations==1);
    auto blocked=[&] {
        bool caught=false;
        try { device.present(); } catch(const std::logic_error&) { caught=true; }
        assert(caught && submissions==1);
    };
    blocked();
    assert(reconstruction_gate.rebuilt(generation));
    blocked();
    assert(!reconstruction_gate.complete_redraw(generation-1));
    blocked();
    assert(!reconstruction_gate.complete_redraw(generation));
    clear_ok=false;
    assert(!vd_sdl_begin_reconstruction_redraw());
    assert(clears==1 && !reconstruction_gate.complete_redraw(generation));
    clear_ok=true; bound=false;
    assert(!vd_sdl_begin_reconstruction_redraw());
    assert(clears==1);
    bound=true;
    assert(vd_sdl_begin_reconstruction_redraw());
    assert(clears==2);
    reconstruction_gate.abort_redraw();
    assert(!reconstruction_gate.complete_redraw(generation));
    assert(vd_sdl_begin_reconstruction_redraw());
    assert(clears==3);
    active=false;
    assert(!vd_sdl_complete_reconstruction_redraw());
    active=true;
    assert(!vd_sdl_complete_reconstruction_redraw());
    assert(vd_sdl_begin_reconstruction_redraw());
    assert(clears==4);
    assert(vd_sdl_complete_reconstruction_redraw());
    indexed_submitted=false;
    device.present();
    assert(indexed_submission_serial==1);
    assert(!reconstruction_gate.can_present(generation+1));
    indexed_submitted=true; yield_lost=true;
    bool caught=false;
    try { device.present(); } catch(const std::logic_error&) { caught=true; }
    assert(caught && indexed_submission_serial==1);
    assert(!reconstruction_gate.can_present(generation+1));
    yield_lost=false;
    device.present();
    assert(indexed_submission_serial==2);
    ++generation;
    device.present();
    assert(indexed_submission_serial==3 && checks==19);
    assert(!native_root.storage && indexed_root.storage==&logical);
    native_root.storage=&physical;
    vd_sdl_retire_reconstruction_owners();
    assert(retire_calls==1 && abandon_calls==1 && generation==4);
    assert(resets==6 && invalidations==2);
    assert(!native_root.storage && indexed_root.storage==&logical);
    assert(!reconstruction_gate.can_present(generation));
}
"""
        with tempfile.TemporaryDirectory() as temp:
            cpp=Path(temp)/"guard.cpp"
            exe=Path(temp)/"guard"
            cpp.write_text(stubs+retire+"\n"+begin+"\n"+complete+"\n"+guard+"  ++submissions;\n"+tail+"\n"+driver)
            for flags in ([], ["-DFF_GPU_CONTEXT_RECOVERY_TEST=1"]):
                subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                                "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                                *flags,"-I",str(root/"source/engine/1sp"),str(cpp),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
