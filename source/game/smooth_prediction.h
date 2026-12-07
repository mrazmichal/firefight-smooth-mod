#ifndef FF_SMOOTH_PREDICTION_H
#define FF_SMOOTH_PREDICTION_H

#include <cmath>

namespace ff_prediction {

inline double fraction(double elapsed, double period)
{
    if (period<=0 || elapsed<=0) return 0;
    if (elapsed>=period) return 1;
    return elapsed/period;
}

inline double decay(double elapsed, double tau)
{
    if (tau<=0) return 0;
    return std::exp(-(elapsed>0?elapsed:0)/tau);
}

// The simulation moves its integer altitude when its time accumulator crosses
// a unit boundary. Reconstruct the fractional altitude without writing it back.
struct Altitude
{
    long long ground_offset=0; // authoritative height in 16.16
    long long current=0;       // visual height, including the time remainder
    long long delta=0;         // signed height change per simulation tick
    long long maximum=0;
};
inline long long clamp_altitude(long long h,long long maximum)
{
    return h<0?0:(h>maximum?maximum:h);
}
inline Altitude altitude(int height,int maximum,int remainder,int per_unit,
                         int ticks,int direction)
{
    constexpr long long one=65536;
    const long long top=maximum>0?maximum*one:0;
    const long long base=clamp_altitude(height*one,top);
    if(per_unit<=0 || ticks<0 ||
       !((direction==1&&base<top)||(direction==-1&&base>0)))
        return {base,base,0,top};
    // A remainder can be retained at an endpoint by the original simulation.
    // Clamp the visual result, never consume or reset the simulation counter.
    const long long part=remainder>0?remainder*one/per_unit:0;
    return {base,clamp_altitude(base+direction*part,top),
            direction*(ticks*one/per_unit),top};
}
inline long long sample_altitude(const Altitude& a,double alpha)
{
    return clamp_altitude(a.current+std::llround(a.delta*fraction(alpha,1)),a.maximum);
}

struct Axis
{
    long long delta=0;
    double correction=0;
    bool valid=false;
};

inline double offset(const Axis& a, double alpha, double weight)
{
    return a.valid ? a.delta*alpha+a.correction*weight : 0;
}

inline long long sample(long long current, const Axis& a, double alpha, double weight)
{
    return current+std::llround(offset(a,alpha,weight));
}

// The old and new models are evaluated at the same wall-clock instant.
// Correction is optional and never affects authoritative state.
inline Axis update(long long previous, long long current, const Axis& old,
                   double old_alpha, double new_alpha, double old_weight,
                   bool correct, long long limit)
{
    const long long d=current-previous;
    if (d>limit || d<-limit) return {};
    Axis next{d,0,true};
    if (correct && old.valid)
    {
        const double error=offset(old,old_alpha,old_weight)-d-d*new_alpha;
        if (std::abs(error)<=limit) next.correction=error;
    }
    return next;
}

} // namespace ff_prediction
#endif
