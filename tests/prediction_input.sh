#!/usr/bin/env bash
# Drive the actual SDL keyboard state through X11, not SDL_PushEvent.
set -euo pipefail
log=$1
expected=$2
shift 2
"$@" >"$log" 2>&1 &
game=$!
cleanup() {
  xdotool keyup Up Left Right 2>/dev/null || true
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
}
trap cleanup EXIT
# This display is private to the game. Wait for its mapped window.
window=""
for ((i=0; i<200; i++)); do
  kill -0 "$game" 2>/dev/null || { cat "$log"; exit 1; }
  window=$(xdotool search --onlyvisible --pid "$game" 2>/dev/null | head -n 1) || true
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
wait "$game"
trap - EXIT
