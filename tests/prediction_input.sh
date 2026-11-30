#!/usr/bin/env bash
# Drive the actual SDL keyboard state through X11, not SDL_PushEvent.
set -euo pipefail
log=$1
expected=$2
shift 2
# Capture rate is independent of the game's render or simulation cadence.
capture_fps=${PREDICTION_CAPTURE_FPS:-30}
case "$capture_fps" in
  30|60) ;;
  *) echo "Unsupported prediction capture rate: $capture_fps (expected 30 or 60)" >&2; exit 1 ;;
esac
# Enable the projection trace for the existing CPU/GPU prediction scenarios.
case "$expected" in
  cpu-gl) camera_backend=cpu ;;
  gpu-gl) camera_backend=gpu ;;
  *) echo "Unsupported prediction backend: $expected" >&2; exit 1 ;;
esac
set -- "$@" camera_trace=1 prediction_reset_trace=1 camera_present_trace=1
# GDB is the parent of the inferior, so no attach permission or core-dump
# configuration is needed. A private Xvfb display permits window discovery
# by visibility instead of debugger PID. Preserve the normal launch path.
if [[ ${PREDICTION_GDB:-0} == 1 ]]; then
  gdb --batch --return-child-result \
    -ex 'set pagination off' -ex 'set debuginfod enabled off' \
    -ex run -ex 'thread apply all bt full' --args "$@" >"$log" 2>&1 &
else
  "$@" >"$log" 2>&1 &
fi
game=$!
capture_pid=""
cleanup() {
  if [[ -n "$capture_pid" ]]; then
    kill "$capture_pid" 2>/dev/null || true
    wait "$capture_pid" 2>/dev/null || true
  fi
  xdotool keyup Up Left Right 2>/dev/null || true
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
}
trap cleanup EXIT
# This display is private to the game. Wait for its mapped window.
window=""
for ((i=0; i<200; i++)); do
  kill -0 "$game" 2>/dev/null || { cat "$log"; exit 1; }
  if [[ ${PREDICTION_GDB:-0} == 1 ]]; then
    window=$(xdotool search --onlyvisible --name 'Fire Fight' 2>/dev/null | head -n 1) || true
  else
    window=$(xdotool search --onlyvisible --pid "$game" 2>/dev/null | head -n 1) || true
  fi
  if [[ -n "$window" ]]; then break; fi
  sleep 0.1
done
[[ -n "$window" ]] || { echo "No mapped game window"; exit 1; }
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]
# Wait for the real post-restart gameplay frame, not a title or menu.
for ((i=0; i<450; i++)); do
  if grep -Eq "RESTARTTRACE gameplay-present [0-9]+ backend=$expected([[:space:]]|$)" "$log"; then break; fi
  kill -0 "$game" 2>/dev/null || { cat "$log"; exit 1; }
  sleep 0.1
done
grep -Eq "RESTARTTRACE gameplay-present [0-9]+ backend=$expected([[:space:]]|$)" "$log"
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]
# Record the displayed X11 window during the same movement scenario. This
# is visual evidence, not a render-cadence measurement or a CPU pixel read.
if [[ ${PREDICTION_CAPTURE:-0} == 1 ]]; then
  video="$(dirname "$log")/prediction.mp4"
  ffmpeg -nostdin -hide_banner -loglevel warning -y \
    -f x11grab -framerate "$capture_fps" -draw_mouse 0 -window_id "$window" -i "$DISPLAY" \
    -t 10 -an -c:v libx264 -preset ultrafast -threads 1 -crf 18 \
    -vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' -pix_fmt yuv420p -movflags +faststart \
    "$video" >"$video.log" 2>&1 &
  capture_pid=$!
  sleep 0.5
  kill -0 "$capture_pid" 2>/dev/null || { cat "$video.log"; exit 1; }
fi
# Default keyboard mapping: Up thrust, Left/Right turn (tests/input/mission1.txt).
xdotool keydown Up
sleep 2
xdotool keydown Left
sleep 1
xdotool keyup Left
xdotool keyup Up
sleep 2
xdotool keydown Right
sleep 1
xdotool keyup Right
sleep 2
[[ $(xdotool getwindowfocus) == "$window" ]]
if [[ -n "$capture_pid" ]]; then
  if ! wait "$capture_pid"; then
    cat "$video.log"
    exit 1
  fi
  capture_pid=""
  frames=$(ffprobe -v error -select_streams v:0 -count_frames \
    -show_entries stream=nb_read_frames -of default=noprint_wrappers=1:nokey=1 "$video")
  if [[ ! "$frames" =~ ^[0-9]+$ ]] || ((frames < 8 * capture_fps)); then
    echo "Incomplete prediction recording: $video ($frames decoded frames)" >&2
    exit 1
  fi
  rate=$(ffprobe -v error -select_streams v:0 -show_entries stream=avg_frame_rate \
    -of default=noprint_wrappers=1:nokey=1 "$video")
  if [[ ! "$rate" =~ ^([0-9]+)/([1-9][0-9]*)$ ]] || \
      (( BASH_REMATCH[1] != capture_fps * BASH_REMATCH[2] )); then
    echo "Unexpected prediction recording rate: $video ($rate; expected ${capture_fps} fps)" >&2
    exit 1
  fi
  echo "Prediction recording: $video ($frames decoded frames; verified $rate fps)"
fi
# Exercise actual eligibility changes after the movement recording. Every
# transition must produce a fresh diagnostic sample, not a startup marker.
wait_reset_state() {
  local pattern=$1 before=$2
  for ((i=0;i<100;i++)); do
    kill -0 "$game" || return 1
    if tail -n "+$((before+1))" "$log" | grep -E "$pattern" >/dev/null; then
      return 0
    fi
    sleep .1
  done
  echo "Missing new prediction reset state: $pattern" >&2
  return 1
}
for transition in 'Pause:1:0' 'Pause:0:0' 'Escape:0:1' 'Escape:0:0'; do
  IFS=: read -r key paused menu <<< "$transition"
  before=$(wc -l <"$log")
  xdotool key --clearmodifiers "$key"
  pattern="PREDRESETTRACE tick=[0-9]+ paused=$paused menu=$menu focused=1 forecast=[01]"
  wait_reset_state "$pattern" "$before"
done
# This Xvfb server is private to the scenario. Focusing its root window
# generates a real FocusOut without creating a second game or injecting SDL events.
root=$(xwininfo -root | awk '/Window id:/ { print $4; exit }')
[[ "$root" =~ ^0x[0-9a-fA-F]+$ ]]
before=$(wc -l <"$log")
xdotool windowfocus --sync "$root"
wait_reset_state 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=0 forecast=[01]' "$before"
before=$(wc -l <"$log")
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]
wait_reset_state 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=1 forecast=[01]' "$before"
if ! wait "$game"; then
  cat "$log"
  exit 1
fi
trap - EXIT
python3 "$(dirname "$0")/check_camera_trace.py" "$log" "$camera_backend" \
  >"$(dirname "$log")/camera-summary.txt"
cat "$(dirname "$log")/camera-summary.txt"
# The movement scenario starts after a confirmed restart. Keep the full
# log for the other validators; presentation ticks are mission-local.
post_restart_log="$(dirname "$log")/camera-post-restart.log"
if ! awk -v backend="$expected" '
  /RESTARTTRACE gameplay-present / {
    if ($0 !~ ("RESTARTTRACE gameplay-present [0-9]+ backend=" backend "([[:space:]]|$)")) exit 2
    if (++markers > 1) exit 2
    next
  }
  markers == 1 { print }
  END { if (markers != 1) exit 2 }
' "$log" >"$post_restart_log"; then
  echo "Expected exactly one confirmed restart for $expected" >&2
  exit 1
fi
python3 "$(dirname "$0")/check_camera_present_trace.py" "$post_restart_log" "$expected" \
  >"$(dirname "$log")/camera-present-summary.txt"
cat "$(dirname "$log")/camera-present-summary.txt"
python3 "$(dirname "$0")/check_prediction_reset_trace.py" "$log" \
  >"$(dirname "$log")/prediction-reset-summary.txt"
cat "$(dirname "$log")/prediction-reset-summary.txt"
