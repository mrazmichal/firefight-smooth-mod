#include "1sp_renderer_lifecycle.h"
using namespace RendererConfig;
int main() {
    Lifecycle l;
    l.configure(resolve("gpu",nullptr,false,false),false);
    if(l.state!=State::cpu) return 1;
    l.configure(resolve("gpu",nullptr,true,true),false);
    l.ready(false);
    if(l.state!=State::failed) return 2;
    l.configure(resolve("auto",nullptr,true,false),false);
    l.ready(true);
    if(l.state!=State::gpu) return 3;
    l.context_lost();
    if(l.generation!=1 || l.state!=State::lost) return 4;
    l.safe_boundary(false);
    if(l.state!=State::failed) return 5;
    l.configure(resolve("gpu",nullptr,true,false),false);
    l.ready(true); l.context_lost(); l.safe_boundary(true);
    if(l.state!=State::cpu || l.generation!=2) return 6;
    l.configure(resolve("gpu",nullptr,true,true),true);
    if(l.state!=State::failed) return 7;
    l.configure(resolve("cpu",nullptr,true,true),false);
    if(l.state!=State::failed) return 8;
    l.configure(resolve("auto",nullptr,true,false),false);
    l.unavailable("probe failed");
    if(l.state!=State::cpu) return 9;
    l.configure(resolve("auto",nullptr,false,true),false);
    if(l.state!=State::failed) return 10;
    l.configure(resolve("bad",nullptr,true,false),false);
    if(l.state!=State::failed) return 11;
    return 0;
}
