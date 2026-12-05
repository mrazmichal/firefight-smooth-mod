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
    // A 3/5-unit climb per tick: legacy heights advance 0,1,1,0,1,
    // but the recovered altitude advances uniformly and joins tick boundaries.
    auto up0=altitude(0,8,3,5,3,1);
    auto up1=altitude(1,8,1,5,3,1);
    auto up2=altitude(1,8,4,5,3,1);
    check(std::abs(sample_altitude(up0,1)-sample_altitude(up1,0))<=1,"climb first boundary continuous");
    check(std::abs(sample_altitude(up1,1)-sample_altitude(up2,0))<=1,"climb stationary integer step continuous");
    check(sample_altitude(up0,.5)>up0.current && sample_altitude(up0,.5)<sample_altitude(up0,1),"climb sub-tick movement");
    check(sample_altitude(altitude(7,8,4,5,3,1),1)==8*one,"climb capped at top");
    check(sample_altitude(altitude(8,8,17,5,3,1),1)==8*one,"top ignores stale remainder");
    auto down=altitude(3,8,2,5,3,-1);
    check(down.current<3*one && sample_altitude(down,1)<down.current,"descent uses signed remainder");
    check(sample_altitude(altitude(1,8,4,5,3,-1),1)==0,"descent capped at ground");
    check(sample_altitude(altitude(0,8,17,5,3,-1),1)==0,"ground ignores stale remainder");
    check(sample_altitude(altitude(4,8,3,5,3,0),1)==4*one,"nonclimbing state exact");
    check(sample_altitude(altitude(4,8,3,0,3,1),1)==4*one,"invalid period safe");
    return failures?1:0;
}
