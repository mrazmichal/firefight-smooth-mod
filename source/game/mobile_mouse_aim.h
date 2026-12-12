#ifndef FF_MOBILE_MOUSE_AIM_H
#define FF_MOBILE_MOUSE_AIM_H

namespace FFMobile {
// Mode 3 already records travel and aim in two signed mouse fields.
// Preserve the old aim codes (1..quality) for existing recordings.
// The next range is independent weapon aim, with a distinct idle code.
constexpr int encode_mouse_aim(int angle,int quality) {
  return angle<0?2*quality+1:quality+1+angle;
}
constexpr bool is_mouse_aim(int code,int quality) {
  return code>quality&&code<=2*quality+1;
}
constexpr int mouse_aim_angle(int code,int quality) {
  return code>quality&&code<=2*quality?code-quality-1:-1;
}
constexpr bool has_aim(int code,int quality) {
  return code>=1&&code<=2*quality;
}
// -1 means no automatic hull turn. Legacy mode-3 packets keep their
// combat-aim priority; new mouse packets turn the hull only for travel.
constexpr int hull_target(int move,int aim,int quality) {
  if(move>quality&&move<=2*quality) return -1; // analog keyboard movement
  if(aim>=1&&aim<=quality) return aim-1;      // legacy combat rotation
  if(move>2*quality&&move<=3*quality) return move-2*quality-1;
  if(move>=1&&move<=quality) return move-1;  // legacy travel
  return -1;
}
}
#endif
