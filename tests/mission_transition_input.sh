#!/usr/bin/env bash
# Capture both actual gameplay windows in one process, using isolated prefs.
set -euo pipefail
log=$1
shift
backend=${MISSION_BACKEND:-gpu-gl}
case "$backend" in gpu-gl|native-cpu-gl|native-cpu-sdl) ;; *) exit 2 ;; esac
"$@" mission_transition_test=1 lifecycle_trace=1 restart_trace=1 \
  restart_test_autostart=1 restart_test_tick=300 >"$log" 2>&1 &
game=$!
cleanup() {
  local status=$?
  kill "$game" 2>/dev/null || true
  wait "$game" 2>/dev/null || true
  if ((status)); then tail -n 100 "$log"; fi
}
trap cleanup EXIT
for level in 0 1; do
  found=0
  for ((i=0;i<600;i++)); do
    kill -0 "$game"
    if grep -Eq "MISSIONTRANSITIONTRACE gameplay-present $level backend=$backend$" "$log"; then
      found=1
      break
    fi
    sleep .1
  done
  ((found)) || { echo "Missing gameplay for mission $level" >&2; exit 1; }
  window=$(xdotool search --onlyvisible --pid "$game" | head -n 1) || true
  [[ -n "$window" ]]
  image="$(dirname "$log")/mission-$level.png"
  import -window "$window" "$image"
  colors=$(identify -format '%k' "$image")
  [[ "$colors" =~ ^[0-9]+$ ]] && ((colors > 1))
  # Reject a capture if the mission ended before the screenshot completed.
  if grep -Eq "LIFECYCLETRACE mission-end $level$" "$log"; then
    echo "Mission $level ended before capture completed" >&2
    exit 1
  fi
done
wait "$game"
if cmp -s "$(dirname "$log")/mission-0.png" "$(dirname "$log")/mission-1.png"; then
  echo "Identical screenshots from distinct missions" >&2
  exit 1
fi
python3 "$(dirname "$0")/check_mission_transition.py" "$log"
grep -Eq 'LIFECYCLETRACE mission-end 1$' "$log"
grep -Eq 'MISSIONTRANSITIONTRACE end-request 0$' "$log"
grep -Eq 'MISSIONTRANSITIONTRACE end-request 1$' "$log"
if [[ "$backend" == gpu-gl ]]; then
  grep -Fq 'strict indexed GPU scene active' "$log"
fi
if [[ "$backend" != native-cpu-sdl ]] && grep -Eq 'using the SDL renderer|video: SDL renderer' "$log"; then
  echo "Unexpected renderer fallback" >&2
  exit 1
fi
trap - EXIT
