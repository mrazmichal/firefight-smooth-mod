#!/usr/bin/env bash
# Capture ordinary CPU/GPU level1 gameplay at zoom 100/125/150 and validate HUD geometry.
set -euo pipefail
if (( $# != 3 )); then
  echo "Usage: $0 OUTPUT_DIR FIREFIGHT_EXECUTABLE DATA_DIR" >&2
  exit 2
fi
out=$1
exe=$2
data=$3
mkdir -p "$out"
source_commit=$(git rev-parse HEAD)
python3 tests/check_zoom_hud_capture_test.py

run_case() {
  local renderer=$1 zoom=$2 widescreen=$3 backend name pref
  if [[ "$renderer" == cpu ]]; then backend=cpu-gl; else backend=gpu-gl; fi
  name="$renderer-$zoom"
  if [[ "$widescreen" != 0 ]]; then name="$renderer-wide-$zoom"; fi
  pref="$out/$name"
  mkdir -p "$pref"
  printf '[Mods]\nfullscreen=dword:0\n' > "$pref/settings.ini"
  local -a base_args=(--data "$data" --pref "$pref" --quit-after 90
    "renderer=$renderer" gl=1 smooth=2 fullscreen=0 sos_none=1 lifecycle_trace=1
    restart_trace=1 restart_test_autostart=1 restart_test_tick=120
    "zoom=$zoom" "widescreen=$widescreen")
  for arg in "${base_args[@]}"; do
    case "$arg" in
      gpu_zoom_replay_test=*|--demo|--demo=*)
        echo "Unexpected replay-only argument in $name: $arg" >&2
        return 2 ;;
    esac
  done
  LIFECYCLE_ZOOM="$zoom" LIBGL_ALWAYS_SOFTWARE=1 timeout 180s xvfb-run -a \
    bash tests/lifecycle_input.sh "$pref/run.log" "$backend" "$exe" \
    "${base_args[@]}"
  python3 - "$pref" "$renderer" "$backend" "$zoom" "$source_commit" "$exe" "$data" <<'PY'
import hashlib, json, pathlib, sys
pref=pathlib.Path(sys.argv[1])
renderer,backend,zoom,commit,exe,data=sys.argv[2],sys.argv[3],int(sys.argv[4]),sys.argv[5],sys.argv[6],sys.argv[7]
widescreen=0 if '-wide-' not in pref.name else 712
def digest(path): return hashlib.sha256(path.read_bytes()).hexdigest()
image,log=pref/'00-gameplay.png',pref/'run.log'
args=['--data',data,'--pref',str(pref),'--quit-after','90',f'renderer={renderer}',
      'gl=1','smooth=2','fullscreen=0','sos_none=1','lifecycle_trace=1','restart_trace=1',
      'restart_test_autostart=1','restart_test_tick=120',f'zoom={zoom}',f'widescreen={widescreen}']
meta={'backend':backend,'zoom':zoom,'source_commit':commit,'replay_override':False,
      'executable_sha256':digest(pathlib.Path(exe)),'game_args':args,
      'image_sha256':digest(image),'log_sha256':digest(log)}
(pref/'capture.json').write_text(json.dumps(meta,indent=2,sort_keys=True)+'\n')
PY
}

run_case cpu 100 0
run_case gpu 100 0
run_case gpu 125 0
run_case gpu 150 0
run_case gpu 100 712
run_case gpu 125 712
run_case gpu 150 712
python3 tests/check_zoom_hud_capture.py --root "$out" --source-commit "$source_commit"
