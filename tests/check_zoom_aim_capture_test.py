import json
from pathlib import Path
import tempfile
import unittest

from check_zoom_aim_capture import validate_case


class ZoomAimCaptureTest(unittest.TestCase):
    def write_case(self, root, name='gpu-125', *, marker=None, input_zoom=125, hash_ok=True):
        directory = root / name
        directory.mkdir(parents=True)
        image = directory / '05-aim.png'
        image.write_bytes(b'actual-screenshot')
        meta = {'source_commit': 'abc123', 'backend': 'gpu-gl', 'zoom': 125,
                'replay_override': False, 'game_args': ['zoom=125', 'widescreen=0'],
                'aim_image_sha256': 'x'}
        if hash_ok:
            import hashlib
            meta['aim_image_sha256'] = hashlib.sha256(image.read_bytes()).hexdigest()
        (directory / 'capture.json').write_text(json.dumps(meta))
        marker = marker or 'WORLD_MARKERTRACE radar=1 aim=1 view=640x400 expanded=1 mouse=240,100'
        (directory / 'run.log').write_text(
            'strict indexed GPU scene active\n' + marker + '\n' +
            f'INPUTVIEWTRACE zoom={input_zoom} rect=64,40,576,360 dst=0,0,640,400 drawable=640,400 window=640,400\n')
        return directory

    def test_accepts_real_zoomed_world_marker(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root)
            result = validate_case(root, 'gpu-125', 'abc123')
            self.assertTrue(result['radar'])
            self.assertTrue(result['aim'])
            self.assertEqual(result['world'], [400, 250])

    def test_rejects_marker_outside_expanded_world(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, marker='WORLD_MARKERTRACE radar=1 aim=1 view=320x200 expanded=0 mouse=240,100')
            with self.assertRaisesRegex(ValueError, 'outside the expected world scope'):
                validate_case(root, 'gpu-125', 'abc123')

    def test_rejects_missing_aim_submission(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, input_zoom=100)
            with self.assertRaisesRegex(ValueError, 'no matching zoom input submission'):
                validate_case(root, 'gpu-125', 'abc123')

    def test_rejects_screenshot_hash_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, hash_ok=False)
            with self.assertRaisesRegex(ValueError, 'screenshot hash mismatch'):
                validate_case(root, 'gpu-125', 'abc123')


if __name__ == '__main__':
    unittest.main()
