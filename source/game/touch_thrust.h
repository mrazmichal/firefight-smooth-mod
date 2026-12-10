#pragma once

namespace ff_touch {
constexpr int weight_one=65536;
// Weight the selected original forward/back and lateral impulses, then
// sum both axes before the common speed limiter.
constexpr int mix_component(int longitudinal,int lateral,int cos_weight,int sin_weight)
{
    const long long f=cos_weight<0?-static_cast<long long>(cos_weight):cos_weight;
    const long long s=sin_weight<0?-static_cast<long long>(sin_weight):sin_weight;
    return static_cast<int>((longitudinal*f+lateral*s)/weight_one);
}
}
