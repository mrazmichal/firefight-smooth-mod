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
