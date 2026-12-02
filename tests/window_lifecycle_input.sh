#!/usr/bin/env bash
# X11 window-manager lifecycle; use a private 1280x1024 Xvfb display.
set -euo pipefail
log=$1
shift
openbox >"$log.wm" 2>&1 &
wm=$!
game=""
cleanup() {
  local status=$?
  if [[ -n "$game" ]]; then kill "$game" 2>/dev/null || true; wait "$game" 2>/dev/null || true; fi
  kill "$wm" 2>/dev/null || true
  wait "$wm" 2>/dev/null || true
  if ((status)); then tail -n 100 "$log" 2>/dev/null || true; fi
}
trap cleanup EXIT
for ((i=0;i<100;i++)); do
  kill -0 "$wm"
  if wmctrl -m >/dev/null 2>&1; then break; fi
  sleep .1
done
wmctrl -m >/dev/null
"$@" resize_trace=1 lifecycle_trace=1 >"$log" 2>&1 &
game=$!
window=""
for ((i=0;i<450;i++)); do
  kill -0 "$game"
  window=$(xdotool search --onlyvisible --pid "$game" 2>/dev/null | head -n 1) || true
  if [[ -n "$window" ]] && grep -Eq 'RESTARTTRACE gameplay-present [0-9]+ backend=gpu-gl([[:space:]]|$)' "$log"; then break; fi
  sleep .1
done
[[ -n "$window" ]]
grep -Eq 'RESTARTTRACE gameplay-present [0-9]+ backend=gpu-gl([[:space:]]|$)' "$log"

wait_state() {
  local pattern=$1 wanted=$2 state
  for ((i=0;i<150;i++)); do
    kill -0 "$game" || return 1
    state=$(xprop -id "$window" _NET_WM_STATE)
    if [[ "$state" == *"$pattern"* ]]; then
      [[ "$wanted" == yes ]] && return 0
    else
      [[ "$wanted" == no ]] && return 0
    fi
    sleep .1
  done
  echo "Window state not reached: $pattern $wanted" >&2
  return 1
}

capture() {
  local name=$1 w=$2 h=$3 before=$4 line image colors
  # INPUTVIEWTRACE follows an actual presentation, including same-size restore.
  # Require both logical window and drawable geometry on this 1x X11 display.
  for ((i=0;i<300;i++)); do
    kill -0 "$game" || return 1
    line=$(tail -n "+$((before+1))" "$log" | grep -E "INPUTVIEWTRACE zoom=100 rect=[0-9]+,[0-9]+,[0-9]+,[0-9]+ dst=[0-9]+,[0-9]+,[0-9]+,[0-9]+ drawable=$w,$h window=$w,$h$" | tail -n 1) || true
    if [[ -n "$line" ]]; then break; fi
    sleep .1
  done
  [[ -n "$line" ]] || { echo "No fresh presentation for $name" >&2; return 1; }
  image="$(dirname "$log")/$name.png"
  import -window "$window" "$image"
  [[ "$(identify -format '%wx%h' "$image")" == "$w"x"$h" ]]
  colors=$(identify -format '%k' "$image")
  [[ "$colors" =~ ^[0-9]+$ ]] && ((colors > 1))
}

before=$(wc -l <"$log")
xdotool windowsize --sync "$window" 800 640
capture windowed 800 640 "$before"

wmctrl -ir "$window" -b add,fullscreen
wait_state _NET_WM_STATE_FULLSCREEN yes
before=$(wc -l <"$log")
capture fullscreen 1280 1024 "$before"

wmctrl -ir "$window" -b remove,fullscreen
wait_state _NET_WM_STATE_FULLSCREEN no
before=$(wc -l <"$log")
capture windowed-return 800 640 "$before"

xdotool windowminimize "$window"
wait_state _NET_WM_STATE_HIDDEN yes
xdotool windowactivate --sync "$window"
wait_state _NET_WM_STATE_HIDDEN no
before=$(wc -l <"$log")
capture restored 800 640 "$before"

wait "$game"
python3 "$(dirname "$0")/check_window_geometry.py" "$log"
# Require actual native geometry for both sizes, not just input trace.
grep -Eq 'RESIZETRACE drawable=800x640 target=800x500 ' "$log"
grep -Eq 'RESIZETRACE drawable=1280x1024 target=1280x800 ' "$log"
if grep -Eq 'using the SDL renderer|video: SDL renderer' "$log"; then
  echo "Unexpected renderer fallback" >&2
  exit 1
fi
