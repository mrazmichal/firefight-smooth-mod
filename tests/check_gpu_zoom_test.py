"""Exercise zoom acceptance with mock replays and temporary synthetic hashes."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).with_name('check_gpu_zoom.cmake')


@unittest.skipUnless(os.name == 'posix', 'requires POSIX mock executable')
class ZoomReplayTest(unittest.TestCase):
    def run_replay(self, mode, expected=None, historical=False):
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
            (root / 'trace').write_text(sync + state)
            game = root / 'game'
            game.write_text('''#!/usr/bin/env python3
import os, pathlib, sys
mode = os.environ['ZOOM_FIXTURE_MODE']
zoom = next(a.split('=')[1] for a in sys.argv if a.startswith('zoom='))
print('in sync to the end')
print('experimental native indexed GPU scene active')
if zoom != '100' or mode == 'stock':
    extent = {'truncated': '', 'zero': '0x400', 'suffix': '800x500broken'}.get(mode, '800x500')
    print(f'GPU zoom replay active percent={zoom} extent={extent}')
    if mode != 'missing':
        print('ZOOMTRACE expanded state guard passed')
trace = pathlib.Path(__file__).with_name('trace').read_text()
if mode == 'changed' and zoom != '100':
    trace = trace.replace('STATETRACE 1 0 0', 'STATETRACE 1 1 0')
print(trace, end='')
''')
            game.chmod(0o755)
            result = subprocess.run(['cmake', f'-DFIREFIGHT={game}', f'-DDATA={root}',
                                     f'-DPREF={root / "prefs"}', '-P', str(harness)],
                                    env=dict(os.environ, ZOOM_FIXTURE_MODE=mode),
                                    capture_output=True, text=True, timeout=30)
            log = result.stdout + result.stderr
            if expected is None:
                self.assertEqual(result.returncode, 0, log)
                self.assertEqual(log.count('Zoom replay passed:'), 6, log)
            else:
                self.assertNotEqual(result.returncode, 0, log)
                self.assertIn(expected, log)

    def test_valid_matrix(self):
        self.run_replay('valid')

    def test_bad_extent(self):
        for mode in ('truncated', 'zero', 'suffix'):
            with self.subTest(mode=mode):
                self.run_replay(mode, 'Expanded world was not exercised')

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
