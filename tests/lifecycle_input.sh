#!/usr/bin/env bash
# Real keyboard events on a private Xvfb display; require new submissions.
set -euo pipefail
log=$1
expected=$2
shift 2
# The driver owns zoom and widescreen so the capture matches the requested scenario.
# A default zoom request leaves the engine setting untouched.
for arg in "$@"; do
  case "$arg" in
    zoom=*|widescreen=*|gpu_zoom_replay_test=*|--demo|--demo=*)
      echo "Unexpected zoom/widescreen/replay argument: $arg" >&2; exit 2 ;;
  esac
done
requested=${LIFECYCLE_ZOOM:-}
aim=${LIFECYCLE_AIM:-0}
case "$aim" in 0|1) ;; *) echo "Unsupported lifecycle aim: $aim" >&2; exit 2 ;; esac
if [[ -z "$requested" ]]; then
  requested=100
  if [[ "$expected" == gpu-gl ]]; then requested=150; fi
fi
case "$expected:$requested" in
  gpu-gl:default) zoom=100 ;;
  gpu-gl:100|gpu-gl:125|gpu-gl:150|cpu-gl:100|cpu-sdl:100|native-cpu-gl:100|native-cpu-gl:125|native-cpu-gl:150|native-cpu-sdl:100|native-cpu-sdl:125|native-cpu-sdl:150)
    zoom=$requested
    set -- "$@" "zoom=$zoom" ;;
  *) echo "Unsupported lifecycle backend/zoom: $expected:$requested" >&2; exit 2 ;;
esac
widescreen=${LIFECYCLE_WIDESCREEN:-0}
case "$widescreen" in
  0|712) set -- "$@" "widescreen=$widescreen" ;;
  *) echo "Unsupported lifecycle widescreen: $widescreen" >&2; exit 2 ;;
esac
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
# Verify the last submitted input rectangle before the state marker.
# Derive the expected input rectangle from the presented drawable geometry.
check_input_view() {
  local event=$1 before=$2 zoom=$3
  local base_width=320
  if [[ "$widescreen" == 712 ]]; then base_width=356; fi
  awk -v before="$before" -v event="$event" -v zoom="$zoom" -v base_width="$base_width" '
    function edge(start, span, world, stock, drawable, window, numerator, denominator) {
      denominator=2*world
      numerator=start*denominator+span*(world+stock)
      if (zoom==100) return int(int(numerator/denominator)*window/drawable)
      return int(numerator*window/(denominator*drawable))
    }
    /INPUTVIEWTRACE zoom=/ {
      line=$0
      sub(/^.*INPUTVIEWTRACE zoom=/,"",line)
      n=split(line,a,/[ ,=]+/)
      valid=(n==17 && a[2]=="rect" && a[7]=="dst" &&
             a[12]=="drawable" && a[15]=="window")
      for(i=1;i<=17;i++)
        if(i!=2 && i!=7 && i!=12 && i!=15 && a[i]!~/^[0-9]+$/) valid=0
      frame=NR
    }
    NR>before && $0 ~ event {
      found=1
      if (!valid || frame<=before || a[1]!=zoom || a[13]<=0 || a[14]<=0 ||
          a[16]<=0 || a[17]<=0 || a[10]<=0 || a[11]<=0) exit 1
      width=int((base_width*zoom+50)/100)
      height=int((200*zoom+50)/100)
      l=edge(a[8],a[10],width,-320,a[13],a[16])
      r=edge(a[8],a[10],width,320,a[13],a[16])
      t=edge(a[9],a[11],height,-200,a[14],a[17])
      b=edge(a[9],a[11],height,200,a[14],a[17])
      if (a[3]!=l || a[4]!=t || a[5]!=r || a[6]!=b ||
          a[5]<=a[3] || a[6]<=a[4]) exit 1
      exit 0
    }
    END { if (!found) exit 1 }
  ' "$log" || { echo "Wrong or missing input viewport: $event zoom=$zoom" >&2; return 1; }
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
check_input_view "RESTARTTRACE gameplay-present [0-9]+ backend=$expected" 0 "$zoom"
capture 00-gameplay
if [[ "$aim" == 1 ]]; then
  local_width=640
  if [[ "$widescreen" == 712 ]]; then local_width=712; fi
  aim_x=$((local_width/2+80))
  aim_y=100
  before=$(wc -l <"$log")
  xdotool key --clearmodifiers F11
  # The Xvfb pointer can start at the requested destination. Move elsewhere
  # first so the following destination always produces a fresh marker trace.
  intermediate_x=$((local_width/2+20))
  xdotool mousemove --window "$window" "$intermediate_x" "$aim_y"
  base_width=320
  if [[ "$widescreen" == 712 ]]; then base_width=356; fi
  world_width=$(((base_width*zoom+50)/100))
  world_height=$(((200*zoom+50)/100))
  expanded=1
  if [[ "$zoom" == 100 ]]; then expanded=0; fi
  wait_new "WORLD_MARKERTRACE radar=1 aim=1 view=${world_width}x${world_height} expanded=$expanded" "$before"
  before=$(wc -l <"$log")
  xdotool mousemove --window "$window" "$aim_x" "$aim_y"
  wait_new "WORLD_MARKERTRACE radar=1 aim=1 view=${world_width}x${world_height} expanded=$expanded" "$before"
  wait_new "INPUTVIEWTRACE zoom=$zoom" "$before"
  check_input_view "INPUTVIEWTRACE zoom=$zoom" "$before" "$zoom"
  capture 05-aim
fi
index=0
for transition in Pause:paused Pause:gameplay Escape:menu Escape:gameplay; do
  key=${transition%:*}
  state=${transition#*:}
  before=$(wc -l <"$log")
  xdotool key --clearmodifiers "$key"
  wait_new "LIFECYCLETRACE $state-present [0-9]+" "$before"
  expected_zoom=100
  if [[ "$state" == gameplay ]]; then
    expected_zoom=$zoom
    wait_new "LIFECYCLEBACKENDTRACE gameplay backend=$expected$" "$before"
  fi
  check_input_view "LIFECYCLETRACE $state-present [0-9]+" "$before" "$expected_zoom"
  index=$((index+1))
  capture "0$index-$state"
done
wait "$game"
trap - EXIT
