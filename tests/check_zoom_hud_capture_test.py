import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).parent))
from check_zoom_hud_capture import validate_case, CASES
from check_hud_geometry import check


class CaptureValidatorTest(unittest.TestCase):
    commit = '0123456789abcdef'

    def write_case(self, root, name, zoom, backend, world=None, input_zoom=None,
                   replay=False, centered_hud=False):
        directory = root / name
        directory.mkdir(parents=True)
        world = world or CASES[name][2]
        input_zoom = zoom if input_zoom is None else input_zoom
        image = directory / '00-gameplay.png'
        frame = Image.new('RGB', (800, 640), (30, 40, 60))
        draw = ImageDraw.Draw(frame)
        bar_width = round(142 * 100 / zoom)
        anchor = 250 if centered_hud else 0
        bar_top = round(anchor + (10 - anchor) * 100 / zoom)
        bar_height = round(12 * 100 / zoom)
        left = 400 - bar_width // 2
        draw.rectangle((left, 70 + bar_top, left + bar_width - 1,
                        70 + bar_top + bar_height - 1), fill=(255, 0, 0))
        frame.save(image)
        log = directory / 'run.log'
        strict = 'strict indexed GPU scene active\n' if backend == 'gpu-gl' else ''
        replay_line = 'GPU zoom replay active\n' if replay else ''
        widescreen = 712 if name.startswith('gpu-wide-') else 0
        base_width = 356 if widescreen else 320
        log.write_text(
            f'{strict}{replay_line}INPUTVIEWTRACE zoom={input_zoom} rect=0,0,1,1 '
            f'dst=0,0,640,400 drawable=640,400 window=640,400\n'
            f'RESTARTTRACE gameplay-present 1 backend={backend} base={base_width}x200 '
            f'world={world[0]}x{world[1]}\n')
        digest = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
        args = [f'zoom={zoom}', f'widescreen={widescreen}']
        meta = {'backend': backend, 'zoom': zoom, 'source_commit': self.commit,
                'replay_override': False, 'game_args': args,
                'image_sha256': digest(image), 'log_sha256': digest(log)}
        (directory / 'capture.json').write_text(json.dumps(meta))

    def test_authentic_matrix_metadata_and_images(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name, (backend, zoom, world) in CASES.items():
                self.write_case(root, name, zoom, backend, world)
            reference = validate_case(root, 'cpu-100', CASES['cpu-100'], self.commit)['metrics']
            for name in CASES:
                if name == 'cpu-100':
                    continue
                sample = validate_case(root, name, CASES[name], self.commit)['metrics']
                check(reference, sample, CASES[name][1])

    def test_rejects_centered_hud_at_expanded_zoom(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, 'cpu-100', 100, 'cpu-gl')
            self.write_case(root, 'gpu-150', 150, 'gpu-gl', centered_hud=True)
            reference = validate_case(root, 'cpu-100', CASES['cpu-100'], self.commit)['metrics']
            sample = validate_case(root, 'gpu-150', CASES['gpu-150'], self.commit)['metrics']
            with self.assertRaisesRegex(ValueError, 'top gap'):
                check(reference, sample, 150)

    def test_rejects_wrong_gameplay_provenance(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, 'gpu-150', 150, 'gpu-gl', input_zoom=125)
            with self.assertRaisesRegex(ValueError, 'input trace'):
                validate_case(root, 'gpu-150', CASES['gpu-150'], self.commit)

    def test_rejects_replay_override_and_wrong_extent(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, 'gpu-125', 125, 'gpu-gl', replay=True)
            with self.assertRaisesRegex(ValueError, 'replay-only'):
                validate_case(root, 'gpu-125', CASES['gpu-125'], self.commit)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, 'gpu-125', 125, 'gpu-gl', world=(320, 200))
            with self.assertRaisesRegex(ValueError, 'extent mismatch'):
                validate_case(root, 'gpu-125', CASES['gpu-125'], self.commit)

    def test_requires_matching_widescreen_provenance(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_case(root, 'gpu-wide-125', 125, 'gpu-gl')
            meta_path = root / 'gpu-wide-125' / 'capture.json'
            meta = json.loads(meta_path.read_text())
            meta['game_args'][-1] = 'widescreen=0'
            meta_path.write_text(json.dumps(meta))
            with self.assertRaisesRegex(ValueError, 'widescreen mode'):
                validate_case(root, 'gpu-wide-125', CASES['gpu-wide-125'], self.commit)


if __name__ == '__main__':
    unittest.main()
