"""Exercise the actual reconstruction orchestration with controlled owners."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

class SceneRebuildTest(unittest.TestCase):
    def test_rebuild(self):
        root=Path(__file__).resolve().parents[1]
        source=(root/"source/engine/1sp/1sp_vdrv.cpp").read_text()
        start=source.index("bool vd_sdl_rebuild_indexed_scene(")
        helper=source[start:source.index("\n}",start)+2]
        start=source.index("bool VD_sdl::try_gameplay_reconstruction()")
        device=source[start:source.index("\n}",start)+2]
        stubs=r"""
#include "1sp_context_loss.h"
#include <cassert>
#include <cstdio>
static ff_render::ReconstructionGate reconstruction_gate;
static bool gl_on=true, strict=true, eligible=true, restore_ok=true, lose_on_acquire=false;
static bool indexed_backend=false,indexed_binding=false,native_backend=false;
struct Root { bool storage=false; };
static Root indexed_root{true},native_root;
static unsigned generation=10,restores=0,acquisitions=0,acknowledgments=0;
static bool ack_ok=true;
static unsigned palette[256];
static const unsigned* expected_palette=palette;
static bool sticky_loss=true;
static bool browser_gl_context_lost() { return sticky_loss; }
static unsigned waits=0;
struct VD_sdl {
    bool try_gameplay_reconstruction();
    int width=640,height=400;
    unsigned argb[256]={0x123456};
};
static unsigned retirements=0;
static void vd_sdl_retire_reconstruction_owners() {
    ++retirements; reconstruction_gate.lost();
    indexed_backend=indexed_binding=native_backend=false;
    native_root.storage=false;
}
static unsigned browser_gl_wait_for_restoration(unsigned max_wait_ms) {
    assert(max_wait_ms==5000 && retirements==waits+1);
    assert(reconstruction_gate.awaiting_rebuild());
    assert(!indexed_backend && !indexed_binding && !native_backend && !native_root.storage);
    ++waits;
    return eligible?3:0;
}
static bool strict_indexed() { return strict; }
static bool browser_gl_restoration_ready(unsigned epoch) { return eligible && epoch==3; }
static bool vd_gl_restore_presentation(const unsigned* colors) {
    assert(colors==expected_palette); ++restores; return restore_ok;
}
static void acquire_indexed_backend(int w,int h) {
    assert(w==640 && h==400 && restores>acquisitions);
    ++acquisitions; indexed_backend=true; indexed_binding=true; ++generation;
    if(lose_on_acquire) eligible=false;
}
static unsigned vd_gl_scene_generation() { return generation; }
static bool browser_gl_acknowledge_restoration(unsigned epoch) {
    assert(epoch==3 && indexed_backend && indexed_binding);
    assert(reconstruction_gate.needs_redraw(generation));
    assert(!reconstruction_gate.can_present(generation));
    ++acknowledgments;
    return ack_ok;
}
"""
        driver=r"""
int main() {
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    reconstruction_gate.lost();
    assert(!vd_sdl_rebuild_indexed_scene(2,640,400,palette));
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,nullptr));
    assert(!vd_sdl_rebuild_indexed_scene(3,0,400,palette));
    native_root.storage=true;
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    native_root.storage=false;
    strict=false;
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    strict=true;
    assert(restores==0 && acquisitions==0);
    restore_ok=false;
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    assert(restores==1 && acquisitions==0 && acknowledgments==0);
    restore_ok=true;
    assert(vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    assert(restores==2 && acquisitions==1 && generation==11 && acknowledgments==1);
    assert(reconstruction_gate.needs_redraw(generation));
    assert(!reconstruction_gate.can_present(generation));
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    reconstruction_gate.lost();
    indexed_backend=indexed_binding=false;
    lose_on_acquire=true;
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    assert(reconstruction_gate.awaiting_rebuild());
    assert(!reconstruction_gate.can_present(generation));
    assert(acknowledgments==1);
    // Simulate fresh owner retirement and restoration, but failed acknowledgment.
    indexed_backend=indexed_binding=false;
    eligible=true; lose_on_acquire=false; ack_ok=false;
    assert(!vd_sdl_rebuild_indexed_scene(3,640,400,palette));
    assert(acknowledgments==2);
    assert(reconstruction_gate.awaiting_rebuild());
    assert(!reconstruction_gate.needs_redraw(generation));
    assert(!reconstruction_gate.can_present(generation));
    VD_sdl device;
    sticky_loss=false;
    assert(!device.try_gameplay_reconstruction());
    sticky_loss=true; eligible=false;
    assert(!device.try_gameplay_reconstruction());
    assert(retirements==1 && waits==1);
    assert(reconstruction_gate.awaiting_rebuild());
    assert(!reconstruction_gate.can_present(generation));
    assert(!indexed_backend && !indexed_binding);
    eligible=true; ack_ok=true; expected_palette=device.argb;
    assert(device.try_gameplay_reconstruction());
    assert(retirements==2 && waits==2 && reconstruction_gate.needs_redraw(generation));
    assert(!reconstruction_gate.can_present(generation));
}
"""
        with tempfile.TemporaryDirectory() as temp:
            cpp=Path(temp)/"rebuild.cpp"
            exe=Path(temp)/"rebuild"
            cpp.write_text(stubs+helper+"\n"+device+"\n"+driver)
            subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                            "-I",str(root/"source/engine/1sp"),str(cpp),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
