"""Exercise zoom acceptance with mock replays and temporary synthetic hashes."""
import hashlib
import json
import shutil
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).with_name('check_gpu_zoom.cmake')


@unittest.skipUnless(os.name == 'posix', 'requires POSIX mock executable')
class ZoomReplayTest(unittest.TestCase):
    def run_replay(self, mode, expected=None, historical=False, weather=False):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            sync = ''.join(f'FF_SYNC tick={i} rng=0 checksum=0\n' for i in range(1, 4279))
            state = ''.join(f'STATETRACE {i} 0 0\n' for i in range(1, 4279))
            source = SCRIPT.read_text()
            if not historical:
                # Only this disposable harness copy uses synthetic reference hashes.
                for old, trace in (
                    ('dc9607b29c19d6d264efec7a77598b8d0f605a332422d17d9eb2f41b5634d89d', sync),
                    ('6610e0c2f5def0ef19099d48b3fec431a4c0edfe4e3354a144e0669195ccd959', state),
                ):
                    self.assertIn(old, source)
                    source = source.replace(old, hashlib.sha256(trace.encode()).hexdigest())
            harness = root / 'harness.cmake'
            harness.write_text(source)
            shutil.copyfile(SCRIPT.with_name('check_weather_trace.py'), root / 'check_weather_trace.py')
            (root / 'trace').write_text(sync + state)
            game = root / 'game'
            game.write_text('''#!/usr/bin/env python3
import os, pathlib, sys
mode = os.environ['ZOOM_FIXTURE_MODE']
zoom = next(a.split('=')[1] for a in sys.argv if a.startswith('zoom='))
print('in sync to the end')
print('experimental native indexed GPU scene active')
wide = int(next(a.split('=')[1] for a in sys.argv if a.startswith('widescreen=')))
if mode != 'missing_startup':
    pixels = 712 if wide else 640
    sides = (pixels - 640) // 2
    if mode == 'bad_startup':
        sides += 2
    print(f'mods: widescreen {pixels}x400 ({sides} columns each side)')
if zoom != '100' or mode == 'stock':
    expected = {(0, '125'): '400x250', (0, '150'): '480x300',
                (1, '125'): '445x250', (1, '150'): '534x300'}.get((wide, zoom), '320x200')
    extent = {'truncated': '', 'zero': '0x400', 'suffix': expected + 'broken',
              'wrong_width': '401x250', 'wrong_height': '400x251'}.get(mode, expected)
    if mode == 'wrong_wide' and wide:
        extent = '400x250'
    print(f'GPU zoom replay active percent={zoom} extent={extent}')
    if mode != 'missing':
        print('ZOOMTRACE expanded state guard passed')
trace = pathlib.Path(__file__).with_name('trace').read_text()
if mode == 'changed' and zoom != '100':
    trace = trace.replace('STATETRACE 1 0 0', 'STATETRACE 1 1 0')
print(trace, end='')
if 'weather_trace=1' in sys.argv and mode != 'weather_missing':
    native = 0 if mode == 'weather_legacy' else 1
    offset = '80,50' if zoom != '100' and mode != 'weather_stock' else '0,0'
    row = f'WEATHERTRACE layer=background-scope native={native} viewport=480,300 offset={offset} item=0 phase=0 anchor=-16,-16 fine=0,0 exact16=0,0 period=0,0'
    if mode == 'weather_stdout':
        print(row)
    else:
        prefs = pathlib.Path(sys.argv[sys.argv.index('--pref')+1])
        (prefs / 'Firefght.log').write_text(row + '\\n')
''')
            game.chmod(0o755)
            result = subprocess.run(['cmake', f'-DFIREFIGHT={game}', f'-DDATA={root}',
                                     f'-DPREF={root / "prefs"}', f'-DWEATHER_TRACE={int(weather)}', '-P', str(harness)],
                                    env=dict(os.environ, ZOOM_FIXTURE_MODE=mode),
                                    capture_output=True, text=True, timeout=30)
            log = result.stdout + result.stderr
            if expected is None:
                self.assertEqual(result.returncode, 0, log)
                self.assertEqual(log.count('Zoom replay passed:'), 6, log)
                reports = list((root / 'prefs').glob('*/weather-report.json'))
                self.assertEqual(len(reports), 6 if weather else 0)
                for report in reports:
                    data = json.loads(report.read_text())
                    self.assertEqual(data['matching_layers'], {'background-scope': 1})
                    self.assertTrue(data['native'])
                    self.assertEqual(data['expanded_required'], not report.parent.name.endswith('zoom100'))
            else:
                self.assertNotEqual(result.returncode, 0, log)
                self.assertIn(expected, log)

    def test_valid_matrix(self):
        self.run_replay('valid')

    def test_weather_matrix(self):
        self.run_replay('valid', weather=True)

    def test_weather_missing_or_wrong_scope(self):
        for mode in ('weather_missing', 'weather_legacy', 'weather_stock', 'weather_stdout'):
            with self.subTest(mode=mode):
                self.run_replay(mode, 'Weather trace validation failed', weather=True)

    def test_weather_preserves_state_hash(self):
        self.run_replay('changed', 'state trace differs from A09', weather=True)

    def test_bad_extent(self):
        for mode in ('truncated', 'zero', 'suffix', 'wrong_width', 'wrong_height', 'wrong_wide'):
            with self.subTest(mode=mode):
                self.run_replay(mode, 'Expanded world was not exercised')

    def test_invalid_stock_viewport(self):
        self.run_replay('missing_startup', 'Missing stock viewport evidence')
        self.run_replay('bad_startup', 'Invalid stock viewport evidence')

    def test_missing_guard(self):
        self.run_replay('missing', 'Expanded world was not exercised')

    def test_stock_expansion(self):
        self.run_replay('stock', 'Stock reference unexpectedly expanded')

    def test_changed_state(self):
        self.run_replay('changed', 'state trace differs from A09')

    def test_historical_hash_not_replaced_in_production(self):
        self.run_replay('valid', 'sync trace differs from A09', historical=True)


if __name__ == '__main__':
    unittest.main()
