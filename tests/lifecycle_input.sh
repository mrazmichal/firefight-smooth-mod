#!/usr/bin/env bash
# Real keyboard events on a private Xvfb display; require new submissions.
set -euo pipefail
log=$1
expected=$2
shift 2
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
xdotool windowfocus --sync "$window"
wait_new() {
  local pattern=$1 before=$2
  for ((i=0;i<450;i++)); do
    kill -0 "$game" || return 1
    if tail -n "+$((before+1))" "$log" | grep -E "$pattern" >/dev/null; then return 0; fi
    sleep .1
  done
  echo "Missing new submission: $pattern" >&2
  return 1
}
capture() {
  local name=$1 image
  image="$(dirname "$log")/$name.png"
  # Read the actual X11 window, never the game's indexed CPU surface.
  import -window "$window" "$image"
  local colors
  colors=$(identify -format '%k' "$image")
  if [[ ! "$colors" =~ ^[0-9]+$ ]] || ((colors < 2)); then
    echo "Uniform or unreadable lifecycle screenshot: $image ($colors colors)" >&2
    return 1
  fi
}
wait_new "RESTARTTRACE gameplay-present [0-9]+ backend=$expected([[:space:]]|$)" 0
capture 00-gameplay
index=0
for transition in Pause:paused Pause:gameplay Escape:menu Escape:gameplay; do
  key=${transition%:*}
  state=${transition#*:}
  before=$(wc -l <"$log")
  xdotool key --clearmodifiers "$key"
  wait_new "LIFECYCLETRACE $state-present [0-9]+" "$before"
  index=$((index+1))
  capture "0$index-$state"
done
wait "$game"
trap - EXIT
