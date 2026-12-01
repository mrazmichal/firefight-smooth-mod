"""Exercise the real lifecycle driver with fake X11 and game processes."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

DRIVER = Path(__file__).with_name('lifecycle_input.sh')
MOCK = r'''#!/usr/bin/env bash
set -euo pipefail
root=$MOCK_DIR
zoom=$MOCK_ZOOM
backend=$MOCK_BACKEND
fault=$MOCK_FAULT
trace() {
    local z=$1 rect width=640
    case "${LIFECYCLE_WIDESCREEN:-0}:$z" in
        0:100) rect=0,0,640,400 ;;
        0:125) rect=64,40,576,360 ;;
        0:150) rect=106,66,533,333 ;;
        712:100) width=712; rect=36,0,676,400 ;;
        712:125) width=712; rect=100,40,612,360 ;;
        712:150) width=712; rect=142,66,569,333 ;;
        *) exit 99 ;;
    esac
    if [[ ${2:-} == wrong ]]; then rect=1,0,640,400; fi
    printf 'INPUTVIEWTRACE zoom=%s rect=%s dst=0,0,%s,400 drawable=%s,400 window=%s,400\n' \
        "$z" "$rect" "$width" "$width" "$width"
}
case "${0##*/}" in
    firefight)
        printf '%s\n' "$@" > "$root/args.txt"
        trace "$zoom"
        printf 'RESTARTTRACE gameplay-present 1 backend=%s\n' "$backend"
        deadline=$((SECONDS+30))
        while [[ ! -e "$root/finished" ]]; do
            (( SECONDS < deadline )) || exit 42
            sleep .02
        done ;;
    xdotool)
        case "$1" in
            search) echo 123 ;;
            mousemove)
                printf '%s\n' "${@: -2}" > "$root/pointer.txt"
                if [[ ${LIFECYCLE_AIM:-0} == 1 ]]; then
                    base=320
                    width=640
                    if [[ ${MOCK_WIDESCREEN:-0} == 712 ]]; then base=356; width=712; fi
                    world_width=$(( (base*zoom+50)/100 ))
                    world_height=$(( (200*zoom+50)/100 ))
                    expanded=1
                    if [[ $zoom == 100 ]]; then expanded=0; fi
                    read -r mouse_x mouse_y <<< "${@: -2}"
                    trace "$zoom" >> "$root/run.log"
                    printf 'WORLD_MARKERTRACE radar=1 aim=1 view=%sx%s expanded=%s mouse=%s,%s\n' \
                        "$world_width" "$world_height" "$expanded" "$mouse_x" "$mouse_y" >> "$root/run.log"
                fi ;;
            key)
                if [[ ${@: -1} == F11 ]]; then
                    base=320
                    width=640
                    if [[ ${MOCK_WIDESCREEN:-0} == 712 ]]; then base=356; width=712; fi
                    world_width=$(( (base*zoom+50)/100 ))
                    world_height=$(( (200*zoom+50)/100 ))
                    expanded=1
                    if [[ $zoom == 100 ]]; then expanded=0; fi
                    trace "$zoom" >> "$root/run.log"
                    printf 'WORLD_MARKERTRACE radar=1 aim=1 view=%sx%s expanded=%s mouse=%s,%s\n' \
                        "$world_width" "$world_height" "$expanded" "$((width/2+80))" 100 >> "$root/run.log"
                    exit 0
                fi
                i=0
                if [[ -e "$root/counter" ]]; then read -r i < "$root/counter"; fi
                states=(paused gameplay menu gameplay)
                keys=(Pause Pause Escape Escape)
                state=${states[i]}
                [[ ${@: -1} == "${keys[i]}" ]]
                z=100
                if [[ $state == gameplay || ( $fault == stale && $i == 0 ) ]]; then z=$zoom; fi
                if [[ $fault != missing || $i != 0 ]]; then
                    wrong=
                    if [[ $fault == rect && $i == 0 ]]; then wrong=wrong; fi
                    trace "$z" "$wrong" >> "$root/run.log"
                fi
                printf 'LIFECYCLETRACE %s-present %d\n' "$state" "$((i+2))" >> "$root/run.log"
                if [[ $state == gameplay ]]; then
                    printf 'LIFECYCLEBACKENDTRACE gameplay backend=%s\n' "$backend" >> "$root/run.log"
                fi
                echo "$((i+1))" > "$root/counter" ;;
        esac ;;
    import) : > "${@: -1}" ;;
    identify)
        if [[ $fault == uniform ]]; then echo 1; else echo 2; fi
        if [[ ${@: -1} == */04-gameplay.png ]]; then : > "$root/finished"; fi ;;
    *) exit 99 ;;
esac
'''


class LifecycleInputTest(unittest.TestCase):
    def run_driver(self, backend, request, zoom, extra=(), fault='', widescreen=None, aim=False):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            executable = root / 'mock'
            executable.write_text(MOCK)
            executable.chmod(0o755)
            for name in ('firefight', 'xdotool', 'import', 'identify'):
                (root / name).symlink_to(executable)
            env = dict(os.environ, PATH=f'{root}:{os.environ["PATH"]}',
                       MOCK_DIR=tmp, MOCK_ZOOM=str(zoom), MOCK_BACKEND=backend,
                       MOCK_FAULT=fault, MOCK_WIDESCREEN=widescreen or '0')
            env.pop('LIFECYCLE_ZOOM', None)
            env.pop('LIFECYCLE_WIDESCREEN', None)
            env.pop('LIFECYCLE_AIM', None)
            if widescreen is not None:
                env['LIFECYCLE_WIDESCREEN'] = widescreen
            if aim:
                env['LIFECYCLE_AIM'] = '1'
            if request is not None:
                env['LIFECYCLE_ZOOM'] = request
            result = subprocess.run(
                ['bash', str(DRIVER), str(root / 'run.log'), backend,
                 str(root / 'firefight'), *extra], env=env, text=True,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=40)
            args_file = root / 'args.txt'
            args = args_file.read_text().splitlines() if args_file.exists() else None
            images = sorted(p.name for p in root.glob('*.png'))
            return result, args, images

    def test_valid_matrix(self):
        for backend, request, zoom in (
                ('gpu-gl', 'default', 100), ('gpu-gl', '100', 100),
                ('gpu-gl', '125', 125), ('gpu-gl', '150', 150),
                ('gpu-gl', None, 150), ('cpu-gl', '100', 100),
                ('cpu-sdl', '100', 100), ('cpu-gl', None, 100),
                *((backend, str(zoom), zoom)
                  for backend in ('native-cpu-gl', 'native-cpu-sdl')
                  for zoom in (100, 125, 150))):
            with self.subTest(backend=backend, request=request):
                result, args, images = self.run_driver(backend, request, zoom)
                self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                self.assertEqual(args, (['widescreen=0'] if request == 'default'
                                        else [f'zoom={zoom}', 'widescreen=0']))
                self.assertEqual(images, ['00-gameplay.png', '01-paused.png',
                                          '02-gameplay.png', '03-menu.png',
                                          '04-gameplay.png'])

    def test_wide_scenario_reaches_the_game(self):
        for zoom in (100, 125, 150):
            with self.subTest(zoom=zoom):
                result, args, _ = self.run_driver('gpu-gl', str(zoom), zoom, widescreen='712')
                self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                self.assertEqual(args, [f'zoom={zoom}', 'widescreen=712'])

    def test_reject_invalid_widescreen(self):
        result, args, _ = self.run_driver('gpu-gl', '125', 125, widescreen='700')
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn('Unsupported lifecycle widescreen', result.stderr)
        self.assertIsNone(args)

    def test_aim_capture_is_opt_in(self):
        plain, _, plain_images = self.run_driver('gpu-gl', '125', 125)
        self.assertEqual(plain.returncode, 0, plain.stderr + plain.stdout)
        self.assertNotIn('05-aim.png', plain_images)
        aimed, _, aimed_images = self.run_driver('gpu-gl', '125', 125,
                                                 widescreen='712', aim=True)
        self.assertEqual(aimed.returncode, 0, aimed.stderr + aimed.stdout)
        self.assertIn('05-aim.png', aimed_images)

    def test_reject_overrides_before_launch(self):
        for request, extra in (('default', ('zoom=125',)),
                               ('125', ('zoom=150',)),
                               ('125', ('widescreen=712',)),
                               ('125', ('gpu_zoom_replay_test=1',)),
                               ('125', ('--demo', 'level1')),
                               ('125', ('--demo=level1',))):
            with self.subTest(request=request, extra=extra):
                result, args, _ = self.run_driver('gpu-gl', request, 125, extra)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn('Unexpected zoom/widescreen/replay argument', result.stderr)
                self.assertIsNone(args)

    def test_reject_invalid_configuration(self):
        for backend, request in (('gpu-gl', '99'), ('gpu-gl', '151'),
                                 ('cpu-gl', '125'), ('cpu-sdl', 'default'),
                                 ('unknown', '100')):
            with self.subTest(backend=backend, request=request):
                result, args, _ = self.run_driver(backend, request, 100)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn('Unsupported lifecycle backend/zoom', result.stderr)
                self.assertIsNone(args)

    def test_reject_bad_evidence(self):
        for fault in ('stale', 'rect', 'missing', 'uniform'):
            with self.subTest(fault=fault):
                result, args, _ = self.run_driver('gpu-gl', '125', 125, fault=fault)
                self.assertNotEqual(result.returncode, 0)
                self.assertIsNotNone(args)
                self.assertIn('Uniform or unreadable' if fault == 'uniform'
                              else 'Wrong or missing input viewport', result.stderr)


if __name__ == '__main__':
    unittest.main()
