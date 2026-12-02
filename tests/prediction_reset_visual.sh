#!/usr/bin/env bash
# Record the actual game window across prediction eligibility resets.
set -euo pipefail

log=$1
expected=$2
events="$(dirname "$log")/reset-visual-events.txt"
video="$(dirname "$log")/reset-visual.mp4"
capture_fps=${PREDICTION_CAPTURE_FPS:-30}
shift 2

case "$expected" in
  cpu-gl|gpu-gl) ;;
  *) echo "Unsupported prediction backend: $expected" >&2; exit 1 ;;
esac
case "$capture_fps" in
  30|60) ;;
  *) echo "Unsupported capture rate: $capture_fps (expected 30 or 60)" >&2; exit 1 ;;
esac

# This is ordinary interactive gameplay. Keep replay-only activation out of
# the command line so the recording demonstrates the normal opt-in path.
for arg in "$@"; do
  case "$arg" in
    zoom=*|gpu_zoom_replay_test=*|--demo|--demo=*)
      echo "Unexpected zoom/replay argument: $arg" >&2; exit 2 ;;
  esac
done
set -- "$@" camera_trace=1 prediction_reset_trace=1 camera_present_trace=1

: >"$log"
printf 'video=%s\ncapture_fps=%s\nbackend=%s\n' "$video" "$capture_fps" "$expected" >"$events"
"$@" >"$log" 2>&1 &
game=$!
capture_pid=""
focus_helper_pid=""
cleanup() {
  local status=$?
  if [[ -n "$capture_pid" ]]; then
    kill "$capture_pid" 2>/dev/null || true
    wait "$capture_pid" 2>/dev/null || true
  fi
  xdotool keyup Up Left Right Pause Escape 2>/dev/null || true
  if [[ -n "$focus_helper_pid" ]]; then
    kill "$focus_helper_pid" 2>/dev/null || true
    wait "$focus_helper_pid" 2>/dev/null || true
  fi
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
  if ((status)); then
    [[ -f "$log" ]] && tail -n 80 "$log" >&2
    [[ -f "$video.log" ]] && tail -n 40 "$video.log" >&2
  fi
}
trap cleanup EXIT

window=""
for ((i=0;i<200;i++)); do
  kill -0 "$game" 2>/dev/null || { cat "$log" >&2; exit 1; }
  window=$(xdotool search --onlyvisible --pid "$game" 2>/dev/null | head -n 1) || true
  [[ -z "$window" ]] || break
  sleep .1
done
[[ -n "$window" ]] || { echo "No mapped game window" >&2; exit 1; }
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]

wait_reset_state() {
  local pattern=$1 before=$2
  for ((i=0;i<100;i++)); do
    kill -0 "$game" 2>/dev/null || return 1
    if tail -n "+$((before+1))" "$log" | grep -E "$pattern" >/dev/null; then
      return 0
    fi
    sleep .1
  done
  echo "Missing new prediction reset state: $pattern" >&2
  return 1
}

wait_gameplay() {
  local pattern="RESTARTTRACE gameplay-present [0-9]+ backend=$expected([[:space:]]|$)"
  for ((i=0;i<450;i++)); do
    grep -Eq "$pattern" "$log" && return 0
    kill -0 "$game" 2>/dev/null || return 1
    sleep .1
  done
  echo "Missing confirmed gameplay frame: $expected" >&2
  return 1
}

wait_gameplay
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]

# Exercise normal movement first, then begin the short review clip immediately
# before the first reset transition (unlike the separate movement recording).
xdotool keydown Up
sleep 1
xdotool keydown Left
sleep 1
xdotool keyup Left
xdotool keyup Up
sleep 1
xdotool keydown Right
sleep 1
xdotool keyup Right
sleep 1

ffmpeg -nostdin -hide_banner -loglevel warning -y \
  -f x11grab -framerate "$capture_fps" -draw_mouse 0 -window_id "$window" -i "$DISPLAY" \
  -t 9 -an -c:v libx264 -preset ultrafast -threads 1 -crf 18 \
  -vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' -pix_fmt yuv420p -movflags +faststart \
  "$video" >"$video.log" 2>&1 &
capture_pid=$!
sleep .2
kill -0 "$capture_pid" 2>/dev/null || { cat "$video.log" >&2; exit 1; }
video_start_ms=$(date +%s%3N)
printf 'video_start_epoch_ms=%s\n' "$video_start_ms" >>"$events"
sleep .8

record_transition() {
  local label=$1 key=$2 pattern=$3 before offset marker
  before=$(wc -l <"$log")
  offset=$(( $(date +%s%3N) - video_start_ms ))
  printf 'event=%s key=%s offset_ms=%s log_line_before=%s\n' \
    "$label" "$key" "$offset" "$before" >>"$events"
  xdotool key --clearmodifiers "$key"
  wait_reset_state "$pattern" "$before"
  marker=$(tail -n "+$((before+1))" "$log" | grep -E -m 1 "$pattern")
  printf 'marker=%s\n' "$marker" >>"$events"
  sleep .75
}

record_transition pause Pause 'PREDRESETTRACE tick=[0-9]+ paused=1 menu=0 focused=1 forecast=[01]'
record_transition resume Pause 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=1 forecast=[01]'
record_transition menu Escape 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=1 focused=1 forecast=[01]'
record_transition menu_back Escape 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=1 forecast=[01]'

# Keep the focus target separate from the captured game window so the recording
# still shows the running frame while SDL receives a normal focus transition.
# Focusing the X root does not reliably produce SDL_WINDOWEVENT_FOCUS_LOST.
# Use a real second top-level window so X11 delivers a normal focus transition.
xmessage -name prediction-focus-target -title prediction-focus-target \
  -geometry 240x80+10+10 \
  -buttons OK -default OK 'Focus target' >/dev/null 2>&1 &
focus_helper_pid=$!
focus_window=""
for ((i=0;i<100;i++)); do
  kill -0 "$focus_helper_pid" 2>/dev/null || { echo "Focus helper exited early" >&2; exit 1; }
  focus_window=$(xdotool search --onlyvisible --name '^prediction-focus-target$' 2>/dev/null | head -n 1) || true
  [[ -z "$focus_window" ]] || break
  sleep .1
done
[[ -n "$focus_window" ]] || { echo "No mapped focus helper window" >&2; exit 1; }
before=$(wc -l <"$log")
offset=$(( $(date +%s%3N) - video_start_ms ))
printf 'event=focus_loss key=windowfocus-helper offset_ms=%s log_line_before=%s\n' \
  "$offset" "$before" >>"$events"
xdotool windowfocus --sync "$focus_window"
wait_reset_state 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=0 forecast=[01]' "$before"
marker=$(tail -n "+$((before+1))" "$log" | grep -E -m 1 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=0 forecast=[01]')
printf 'marker=%s\n' "$marker" >>"$events"
sleep .75
kill "$focus_helper_pid" 2>/dev/null || true
wait "$focus_helper_pid" 2>/dev/null || true
focus_helper_pid=""

before=$(wc -l <"$log")
offset=$(( $(date +%s%3N) - video_start_ms ))
printf 'event=refocus key=windowfocus-game offset_ms=%s log_line_before=%s\n' \
  "$offset" "$before" >>"$events"
xdotool windowfocus --sync "$window"
[[ $(xdotool getwindowfocus) == "$window" ]]
wait_reset_state 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=1 forecast=[01]' "$before"
marker=$(tail -n "+$((before+1))" "$log" | grep -E -m 1 'PREDRESETTRACE tick=[0-9]+ paused=0 menu=0 focused=1 forecast=[01]')
printf 'marker=%s\n' "$marker" >>"$events"
sleep 1

if ! wait "$capture_pid"; then
  capture_pid=""
  cat "$video.log" >&2
  exit 1
fi
capture_pid=""
video_end_ms=$(date +%s%3N)
printf 'video_end_epoch_ms=%s\n' "$video_end_ms" >>"$events"
frames=$(ffprobe -v error -select_streams v:0 -count_frames \
  -show_entries stream=nb_read_frames -of default=noprint_wrappers=1:nokey=1 "$video")
rate=$(ffprobe -v error -select_streams v:0 -show_entries stream=avg_frame_rate \
  -of default=noprint_wrappers=1:nokey=1 "$video")
if [[ ! "$frames" =~ ^[0-9]+$ ]] || ((frames < 8 * capture_fps)); then
  echo "Incomplete reset recording: $video ($frames decoded frames)" >&2
  exit 1
fi
if [[ ! "$rate" =~ ^([0-9]+)/([1-9][0-9]*)$ ]] || \
   (( BASH_REMATCH[1] != capture_fps * BASH_REMATCH[2] )); then
  echo "Unexpected reset recording rate: $video ($rate; expected ${capture_fps} fps)" >&2
  exit 1
fi
printf 'video_frames=%s\nvideo_rate=%s\n' "$frames" "$rate" >>"$events"

# Reuse the production-log validators; preserve the full log for independent
# review and correlation with the event sidecar and X11 recording.
grep -Fq 'prediction enabled: experimental desktop opt-in' "$log"
grep -Eq 'PREDICTTRACE [0-9]+ [0-9]+ [0-9]+\.[0-9]+' "$log"
grep -Eq 'PREDICTSTATE unchanged frame=[0-9]+' "$log"
grep -Eq 'FF_SYNC tick=[0-9]+ rng=[0-9]+ checksum=' "$log"
grep -Eq 'STATETRACE [0-9]+ [0-9]+ [0-9]+' "$log"
if [[ "$expected" == gpu-gl ]]; then
  grep -Fq 'strict indexed GPU scene active' "$log"
fi
python3 "$(dirname "$0")/check_prediction_reset_trace.py" "$log" \
  >"$(dirname "$log")/reset-visual-summary.txt"
cat "$(dirname "$log")/reset-visual-summary.txt"
wait "$game"
trap - EXIT
