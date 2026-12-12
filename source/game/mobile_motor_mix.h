#ifndef FF_MOBILE_MOTOR_MIX_H
#define FF_MOBILE_MOTOR_MIX_H
// Fixed-point, deterministic motor mixer. Inputs are signed Q16 direction
// components in unprojected game coordinates and original per-tick impulses.
namespace FFMobile {
constexpr int one=65536;
struct MotorMix { int forward,side; };
inline int scaled(int value,int duty) {
  return static_cast<int>(static_cast<long long>(value)*duty/one);
}
inline MotorMix motor_mix(int longitudinal,int lateral,int forward,int side) {
  const int f=longitudinal<0?-longitudinal:longitudinal;
  const int s=lateral<0?-lateral:lateral;
  if((!f&&!s)||forward<=0||side<=0) return {0,0};
  if(!s) return {one,0};
  if(!f) return {0,one};
  // Maximize thrust along the requested direction without exceeding either
  // motor's original full impulse or the stronger motor's full magnitude.
  // Keep the limiting impulse in Q16 too; rounding it to a whole
  // impulse here unnecessarily reduces thrust before duty calculation.
  long long strength=static_cast<long long>(forward>side?forward:side)*one;
  const long long f_limit=static_cast<long long>(forward)*one*one/f;
  const long long s_limit=static_cast<long long>(side)*one*one/s;
  if(f_limit<strength) strength=f_limit;
  if(s_limit<strength) strength=s_limit;
  const int fd=static_cast<int>(strength*f/(static_cast<long long>(forward)*one));
  const int sd=static_cast<int>(strength*s/(static_cast<long long>(side)*one));
  return {fd>one?one:fd,sd>one?one:sd};
}
}
#endif
