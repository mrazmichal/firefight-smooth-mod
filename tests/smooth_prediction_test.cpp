#include "smooth_prediction.h"
#include <cmath>
#include <iostream>

using namespace ff_prediction;

int main()
{
    int failures=0;
    auto check=[&](bool ok,const char* name) {
        if(!ok) { std::cerr<<name<<'\n'; ++failures; }
    };
    const long long one=65536;
    const auto a=update(100*one,106*one,{},1,0,0,false,32*one);
    check(sample(106*one,a,0,0)==106*one,"no mandatory tick delay");
    check(sample(106*one,a,.5,0)==109*one,"midpoint prediction");
    check(sample(106*one,a,1,0)==112*one,"one tick prediction");
    check(fraction(.2,.033)==1 && fraction(-.1,.033)==0,"bounded horizon");
    const auto b=update(106*one,110*one,a,1,0,0,true,32*one);
    check(sample(110*one,b,0,1)==112*one,"correction continuous at tick");
    check(sample(110*one,b,0,decay(.012,.012))<112*one,"correction decays");
    const auto c=update(110*one,111*one,b,.5,0,decay(.0165,.012),true,32*one);
    check(std::abs(sample(111*one,c,0,1)-sample(110*one,b,.5,decay(.0165,.012)))<=1,"repeated correction");
    const auto jump=update(110*one,200*one,b,1,0,1,true,32*one);
    check(!jump.valid && sample(200*one,jump,1,1)==200*one,"teleport resets");
    const auto no_correction=update(106*one,110*one,a,1,0,1,false,32*one);
    check(sample(110*one,no_correction,0,1)==110*one,"correction disabled");
    return failures?1:0;
}
