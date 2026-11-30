"""Exercise the actual CMake driver and weather validator with a mock replay."""
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
MOCK = """#!/usr/bin/env python3
import os
import sys
from pathlib import Path
a = sys.argv[1:]
assert 'weather_trace=1' in a and 'mission_render_every=1' in a
assert a[a.index('--demo')+1].startswith('!')
native = int('gpu_native=1' in a)
mode = os.environ.get('WEATHER_FIXTURE_MODE', '')
print('video: OpenGL fixture')
print('in sync to the end')
if native and mode != 'backend':
    print('experimental native indexed GPU scene active')
if native:
    report = 'GPU frame transfers: legacy=0 seed=0 readback=0 uploaded=%d readpixels=0' % (mode == 'transfer')
    if mode != 'transfer-missing':
        print(report + ('oops' if mode == 'transfer-suffix' else ''))
    if mode == 'transfer-multiple':
        print(report)
    elif mode == 'transfer-truncated':
        print('GPU frame transfers: truncated')
    elif mode == 'transfer-negative':
        print(report.replace('readpixels=0', 'readpixels=-1'))
    elif mode == 'transfer-prefix':
        print('GPU frame transfers: bogus ' + report)
for tick in (1, 2, 3):
    actual = tick + int(native and mode == 'gap' and tick == 3)
    print('FF_SYNC tick=%d rng=123 checksum=%d' % (actual, tick + int(native and mode == 'sync')))
    print('STATETRACE %d 123 %d' % (tick, tick + int(native and mode == 'state')))
layer = 'cloud' if mode == 'cloud' else 'fog'
row = 'WEATHERTRACE layer=%s native=%d viewport=640,400 offset=0,0 item=0 phase=1 anchor=0,0 fine=0,0 exact16=0,0 period=320,200' % (layer, 0 if mode == 'scope' else native)
if mode == 'stdout-only':
    print(row)
elif mode != 'missing-log':
    log = Path(a[a.index('--pref')+1]) / 'Firefght.log'
    log.write_text(('' if native and mode == 'missing' else row) + '\\n')
"""


class WeatherReplayTest(unittest.TestCase):
    def run_driver(self, mode='', header=None, layer=None):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game = root / 'mock-game'
            game.write_text(MOCK)
            game.chmod(0o755)
            demo = root / 'gray1.rec'
            if header is None:
                header = struct.pack('<6IH i256si', 0, 0, 1, 290, 3, 1,
                                     264, 1, b'gray1', 0)
            demo.write_bytes(header)
            prefs = root / 'prefs'
            result = subprocess.run(
                ['cmake', f'-DFIREFIGHT={game}', f'-DDATA={root}',
                 f'-DPREF={prefs}', f'-DDEMO_FILE={demo}',
                 *([f'-DWEATHER_LAYER={layer}'] if layer is not None else []),
                 '-P', str(HERE / 'check_gpu_weather.cmake')],
                env=dict(os.environ, WEATHER_FIXTURE_MODE=mode),
                capture_output=True, text=True, timeout=30)
            reports = {}
            for backend in ('cpu', 'native'):
                report = prefs / backend / 'weather-report.json'
                if report.exists() and report.stat().st_size:
                    reports[backend] = json.loads(report.read_text())
            return result, reports

    def test_success(self):
        result, reports = self.run_driver()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(set(reports), {'cpu', 'native'})
        for backend, report in reports.items():
            self.assertEqual(report['native'], backend == 'native')
            self.assertEqual(report['matching_layers'], {'fog': 1})

    def test_cloud_scope(self):
        result, reports = self.run_driver('cloud', layer='cloud')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(set(reports), {'cpu', 'native'})
        for backend, report in reports.items():
            self.assertEqual(report['native'], backend == 'native')
            self.assertEqual(report['matching_layers'], {'cloud': 1})

    def test_reject_wrong_weather_layer(self):
        for mode, layer in (('', 'cloud'), ('cloud', 'fog')):
            with self.subTest(mode=mode, layer=layer):
                result, _ = self.run_driver(mode, layer=layer)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(f'{layer} evidence missing or invalid', result.stderr)
        result, _ = self.run_driver(layer='background-scope')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Unsupported WEATHER_LAYER', result.stderr)

    def test_multiple_transfer_reports(self):
        result, _ = self.run_driver('transfer-multiple')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_reject_malformed_transfer_reports(self):
        for mode in ('transfer-suffix', 'transfer-truncated',
                     'transfer-negative', 'transfer-prefix'):
            with self.subTest(mode=mode):
                result, _ = self.run_driver(mode)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('Unexpected GPU frame transfer', result.stderr)

    def test_reject_invalid_evidence(self):
        for mode, reason in (
            ('backend', 'Native backend not activated'),
            ('transfer', 'Unexpected GPU frame transfer'),
            ('transfer-missing', 'Missing GPU transfer reports'),
            ('gap', 'discontinuous sync trace'),
            ('sync', 'CPU/native sync trace differs'),
            ('state', 'CPU/native state trace differs'),
            ('missing', 'fog evidence missing or invalid'),
            ('scope', 'fog evidence missing or invalid'),
            ('stdout-only', 'fog evidence missing or invalid'),
            ('missing-log', 'fog evidence missing or invalid'),
        ):
            with self.subTest(mode=mode):
                result, _ = self.run_driver(mode)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(reason, result.stderr)

    def test_reject_truncated_header(self):
        result, _ = self.run_driver(header=b'\0' * 289)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Truncated demo header', result.stderr)

    def test_reject_wrong_mission(self):
        header = struct.pack('<6IH i256si', 0, 0, 1, 290, 3, 1,
                             264, 1, b'gray2', 0)
        result, _ = self.run_driver(header=header)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Expected version 1 gray1 demo header', result.stderr)


if __name__ == '__main__':
    unittest.main()
