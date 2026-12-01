#!/usr/bin/env bash
# Real X11 window resize after confirmed strict GPU gameplay.
set -euo pipefail
log=$1
shift
backend=${RESIZE_BACKEND:-gpu-gl}
case "$backend" in gpu-gl|native-cpu-gl|native-cpu-sdl) ;; *) exit 2 ;; esac
"$@" >"$log" 2>&1 &
game=$!
cleanup() {
  local status=$?
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
  if ((status)); then tail -n 100 "$log"; fi
}
trap cleanup EXIT
window=""
for ((i=0;i<200;i++)); do
  kill -0 "$game"
  window=$(xdotool search --onlyvisible --pid "$game" 2>/dev/null | head -n 1) || true
  [[ -z "$window" ]] || break
  sleep .1
done
[[ -n "$window" ]]
wait_trace() {
  local pattern=$1 before=$2 line
  for ((i=0;i<450;i++)); do
    kill -0 "$game" || return 1
    line=$(tail -n "+$((before+1))" "$log" | grep -E "$pattern" | tail -n 1) || true
    if [[ -n "$line" ]]; then printf '%s\n' "$line"; return 0; fi
    sleep .1
  done
  echo "Missing new submission: $pattern" >&2
  return 1
}
wait_trace "RESTARTTRACE gameplay-present [0-9]+ backend=$backend([[:space:]]|$)" 0 >/dev/null
# First establish a fresh controlled size, then check A -> B -> A.
# Both dimensions are deliberately different from a 640x400 art grid.
previous=0
index=0
for size in 800:640 960:540 800:640; do
  w=${size%:*}
  h=${size#*:}
  before=$(wc -l <"$log")
  xdotool windowsize --sync "$window" "$w" "$h"
  if [[ "$backend" == gpu-gl ]]; then
    line=$(wait_trace "RESIZETRACE drawable=${w}x${h} target=[0-9]+x[0-9]+ generation=[0-9]+ legacy=0 seed=0 readback=0 uploaded=0 readpixels=0$" "$before")
    [[ "$line" =~ target=([0-9]+)x([0-9]+)\ generation=([0-9]+) ]]
    tw=${BASH_REMATCH[1]}
    th=${BASH_REMATCH[2]}
    generation=${BASH_REMATCH[3]}
    ((generation > previous))
    previous=$generation
  else
    line=$(wait_trace "NATIVECPURESIZETRACE backend=$backend drawable=${w}x${h} target=[0-9]+x[0-9]+$" "$before")
    [[ "$line" =~ target=([0-9]+)x([0-9]+)$ ]]
    tw=${BASH_REMATCH[1]}
    th=${BASH_REMATCH[2]}
  fi
  # Stock square-pixel 8:5 aspect, fill enabled, centered letterbox.
  # These sizes yield exact integer fitted extents.
  if ((w*5 <= h*8)); then
    ((tw == w && th == w*5/8))
  else
    ((th == h && tw == h*8/5))
  fi
  index=$((index+1))
  image="$(dirname "$log")/resize-$index.png"
  import -window "$window" "$image"
  [[ "$(identify -format '%wx%h' "$image")" == "${w}x${h}" ]]
  colors=$(identify -format '%k' "$image")
  [[ "$colors" =~ ^[0-9]+$ ]] && ((colors > 1))
done
wait "$game"
trap - EXIT
