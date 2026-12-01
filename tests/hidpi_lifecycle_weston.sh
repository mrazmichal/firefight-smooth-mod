#!/usr/bin/env bash
# Run the real SDL/OpenGL game on a 2x-scaled headless Wayland output.
set -euo pipefail
out=$1
exe=$2
data=$3
mkdir -p "$out"
pref="$out/pref"
mkdir -p "$pref"
printf '[Mods]\nfullscreen=dword:0\n' >"$pref/settings.ini"

runtime_dir="${XDG_RUNTIME_DIR:-${RUNNER_TEMP:-/tmp}/firefight-weston-runtime}"
mkdir -p "$runtime_dir"
chmod 700 "$runtime_dir"
export XDG_RUNTIME_DIR="$runtime_dir"
export WAYLAND_DISPLAY=firefight-hidpi
compositor="${HIDPI_COMPOSITOR:-weston}"
if [[ "$compositor" == sway ]]; then
  export SWAYSOCK="$runtime_dir/sway-ipc.sock"
  cat >"$out/sway.conf" <<'EOF'
output * mode 1280x800 scale 2
seat * fallback true
EOF
  WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman \
    sway --config "$out/sway.conf" --debug >"$out/sway.log" 2>&1 &
else
  weston --backend=headless-backend.so --renderer=pixman --width=1280 --height=800 \
    --scale=2 --socket="$WAYLAND_DISPLAY" --idle-time=0 --no-config \
    >"$out/weston.log" 2>&1 &
fi
compositor_pid=$!
game_pid=""
cleanup() {
  local status=$?
  if [[ -n "$game_pid" ]]; then
    kill "$game_pid" 2>/dev/null || true
    wait "$game_pid" 2>/dev/null || true
  fi
  kill "$compositor_pid" 2>/dev/null || true
  wait "$compositor_pid" 2>/dev/null || true
  if ((status)); then
    tail -n 100 "$out/run.log" 2>/dev/null || true
    tail -n 100 "$out/$compositor.log" 2>/dev/null || true
  fi
}
trap cleanup EXIT

ready=0
for ((i=0;i<200;i++)); do
  kill -0 "$compositor_pid" 2>/dev/null || { echo "$compositor exited before creating output" >&2; exit 1; }
  if [[ "$compositor" == sway ]]; then
    for socket in "$XDG_RUNTIME_DIR"/wayland-*; do
      if [[ -S "$socket" ]]; then
        export WAYLAND_DISPLAY="${socket##*/}"
        break
      fi
    done
  fi
  if [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && wayland-info >"$out/wayland-info.txt" 2>&1 && \
     grep -Eq 'scale:[[:space:]]*2([,[:space:]]|$)' "$out/wayland-info.txt"; then
    ready=1
    break
  fi
  sleep .1
done
((ready)) || { echo "No Wayland output reporting scale 2" >&2; exit 1; }

if ! SDL_VIDEODRIVER=wayland LIBGL_ALWAYS_SOFTWARE=1 timeout 20s "$exe" \
  --data "$data" --pref "$pref" --quit-after 12 \
  renderer=gpu gl=1 smooth=2 presentation=2 fullscreen=0 widescreen=0 sos_none=1 \
  restart_trace=1 restart_test_autostart=1 restart_test_tick=120 \
  resize_trace=1 lifecycle_trace=1 hidpi_lifecycle_test=1 >"$out/run.log" 2>&1; then
  echo "HiDPI gameplay run failed" >&2
  exit 1
fi
grep -Fq 'strict indexed GPU scene active' "$out/run.log"
grep -Eq 'RESTARTTRACE gameplay-present [0-9]+ backend=gpu-gl([[:space:]]|$)' "$out/run.log"
python3 "$(dirname "$0")/check_hidpi_lifecycle.py" "$out/run.log" | tee "$out/summary.txt"
