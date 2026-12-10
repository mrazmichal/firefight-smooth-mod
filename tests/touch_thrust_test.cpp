#include "touch_thrust.h"
#include <iostream>

int main()
{
    using ff_touch::mix_component;
    constexpr int one=ff_touch::weight_one;
    constexpr int diag=46341;
    int failures=0;
    auto check=[&](bool ok,const char* name) {
        if(!ok) { std::cerr<<name<<'\n'; ++failures; }
    };
    check(mix_component(1000,2000,one,0)==1000,"forward");
    check(mix_component(-1000,2000,-one,0)==-1000,"reverse");
    check(mix_component(1000,2000,0,one)==2000,"strafe right");
    check(mix_component(1000,-2000,0,-one)==-2000,"strafe left");
    check(mix_component(1000,0,diag,diag)==707,"diagonal forward weight");
    check(mix_component(0,-2000,diag,-diag)==-1414,"diagonal strafe weight");
    check(mix_component(1000,-2000,diag,-diag)==-707,"combined opposite components");
    check(mix_component(2000,1000,diag,diag)==2121,"turbo and strafe use separate strengths");
    check(mix_component(1000000000,1000000000,one,0)==1000000000,"wide intermediate");
    return failures?1:0;
}
