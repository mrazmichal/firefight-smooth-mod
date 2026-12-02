#!/usr/bin/env bash
# Capture actual rain3 gameplay through the normal GL paths at wide zoom-out.
set -euo pipefail

backend=$1
firefight=$2
data=$3
demo=$4
out=$5
weather=${6:-rain3}
case "$backend" in cpu|native) ;; *) echo "unsupported backend: $backend" >&2; exit 2 ;; esac
case "$weather" in rain3|snow2) ;; *) echo "unsupported weather: $weather" >&2; exit 2 ;; esac
mkdir -p "$out"
pref="$out/pref"
log="$out/game.log"
video="$out/$weather-wide-zoom150.mp4"
events="$out/events.txt"
mkdir -p "$pref"
printf '[Mods]\nfullscreen=dword:0\n' > "$pref/settings.ini"

native=0
if [[ "$backend" == native ]]; then native=1; fi
"$firefight" --data "$data" --pref "$pref" --fast --demo "!$demo" \
  gl=1 gpu_native="$native" gpu_indexed=0 gpu_transfer_stats=1 \
  fullscreen=0 scale=1 smooth=2 widescreen=1 zoom=150 sos_none=1 \
  replay_sync_trace=1 simulation_state_trace=1 \
  mission_render_every=1 > "$log" 2>&1 &
game=$!
capture_pid=""
cleanup() {
  local status=$?
  if [[ -n "$capture_pid" ]]; then
    kill "$capture_pid" 2>/dev/null || true
    wait "$capture_pid" 2>/dev/null || true
  fi
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
  if ((status)); then tail -n 100 "$log" >&2; fi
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
# Playback is driven by the recorded demo, and x11grab addresses the window ID
# directly; Xvfb does not guarantee a window manager or active-window focus.

wait_ticks() {
  local wanted=$1
  for ((i=0;i<600;i++)); do
    kill -0 "$game" 2>/dev/null || return 1
    local count
    count=$(grep -c '^FF_SYNC tick=' "$log" || true)
    ((count >= wanted)) && return 0
    sleep .1
  done
  echo "Timed out waiting for $wanted game ticks" >&2
  return 1
}
for ((i=0;i<600;i++)); do
  kill -0 "$game" 2>/dev/null || { cat "$log" >&2; exit 1; }
  grep -Fq "playing demo !$demo" "$log" && break
  sleep .1
done
grep -Fq "playing demo !$demo" "$log" || {
  echo "Timed out waiting for demo playback startup" >&2
  exit 1
}
wait_ticks 90
start_tick=$(grep '^FF_SYNC tick=' "$log" | tail -n 1 | sed -E 's/^FF_SYNC tick=([0-9]+).*/\1/')
video_start_ms=$(date +%s%3N)
printf 'backend=%s\ndemo=%s\nweather=%s\nzoom=150\nwidescreen=1\ncapture_start_epoch_ms=%s\ncapture_start_tick=%s\n' \
  "$backend" "$demo" "$weather" "$video_start_ms" "$start_tick" > "$events"
ffmpeg -nostdin -hide_banner -loglevel warning -y \
  -f x11grab -framerate 30 -draw_mouse 0 -window_id "$window" -i "$DISPLAY" \
  -t 8 -an -c:v libx264 -preset ultrafast -threads 1 -crf 18 \
  -vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' -pix_fmt yuv420p -movflags +faststart \
  "$video" > "$video.log" 2>&1 &
capture_pid=$!
sleep .2
kill -0 "$capture_pid" 2>/dev/null || { cat "$video.log" >&2; exit 1; }
if ! wait "$capture_pid"; then capture_pid=""; cat "$video.log" >&2; exit 1; fi
capture_pid=""
end_tick=$(grep '^FF_SYNC tick=' "$log" | tail -n 1 | sed -E 's/^FF_SYNC tick=([0-9]+).*/\1/')
video_end_ms=$(date +%s%3N)
frames=$(ffprobe -v error -select_streams v:0 -count_frames \
  -show_entries stream=nb_read_frames -of default=nw=1:nk=1 "$video")
rate=$(ffprobe -v error -select_streams v:0 -show_entries stream=avg_frame_rate \
  -of default=nw=1:nk=1 "$video")
if [[ ! "$frames" =~ ^[0-9]+$ ]] || ((frames < 7 * 30)) || [[ "$rate" != 30/1 ]]; then
  echo "Invalid rain gameplay capture: frames=$frames rate=$rate" >&2
  exit 1
fi
printf 'capture_end_epoch_ms=%s\ncapture_end_tick=%s\nvideo_frames=%s\nvideo_rate=%s\n' \
  "$video_end_ms" "$end_tick" "$frames" "$rate" >> "$events"
for second in 1 3 6; do
  ffmpeg -nostdin -hide_banner -loglevel error -y -ss "$second" -i "$video" \
    -frames:v 1 "$out/$weather-wide-zoom150-${second}s.png"
done

# Let the mission finish so that this is a full deterministic gameplay replay,
# and preserve comparable CPU/GPU simulation traces through end-of-demo.
wait "$game"
trap - EXIT
grep -Fq 'demo '"!$demo"': in sync to the end' "$log"
if [[ "$backend" == native ]]; then
  grep -Fq 'experimental native indexed GPU scene active' "$log"
  if grep -Eq 'using the SDL renderer|video: SDL renderer' "$log"; then
    echo "strict native rain replay fell back to SDL" >&2; exit 1
  fi
fi
