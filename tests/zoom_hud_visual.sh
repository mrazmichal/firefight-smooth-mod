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
  local -a base_args=(--data "$data" --pref "$pref" --quit-after 30
    "renderer=$renderer" gl=1 smooth=2 fullscreen=0 sos_none=1 lifecycle_trace=1
    restart_trace=1 restart_test_autostart=1 restart_test_tick=120)
  LIFECYCLE_ZOOM="$zoom" LIFECYCLE_WIDESCREEN="$widescreen" \
    LIFECYCLE_AIM="${LIFECYCLE_AIM:-0}" LIBGL_ALWAYS_SOFTWARE=1 timeout 180s xvfb-run -a \
    bash tests/lifecycle_input.sh "$pref/run.log" "$backend" "$exe" \
    "${base_args[@]}"
  python3 - "$pref" "$backend" "$zoom" "$source_commit" "$exe" \
    "${base_args[@]}" "zoom=$zoom" "widescreen=$widescreen" <<'PY'
import hashlib, json, pathlib, sys
pref=pathlib.Path(sys.argv[1])
backend,zoom,commit,exe=sys.argv[2],int(sys.argv[3]),sys.argv[4],sys.argv[5]
def digest(path): return hashlib.sha256(path.read_bytes()).hexdigest()
image,log=pref/'00-gameplay.png',pref/'run.log'
meta={'backend':backend,'zoom':zoom,'source_commit':commit,'replay_override':False,
      'executable_sha256':digest(pathlib.Path(exe)),'game_args':sys.argv[6:],
      'image_sha256':digest(image),'log_sha256':digest(log)}
aim=pref/'05-aim.png'
if aim.is_file(): meta['aim_image_sha256']=digest(aim)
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
if [[ "${LIFECYCLE_AIM:-0}" == 1 ]]; then
  python3 tests/check_zoom_aim_capture.py --root "$out" --source-commit "$source_commit"
fi
