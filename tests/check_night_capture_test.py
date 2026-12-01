"""Behavioral tests for real-game night/lightning capture validation."""
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from check_night_capture import validate


class NightCaptureValidatorTest(unittest.TestCase):
    width = 80
    height = 60
    frames = 10

    def make_capture(self, root, *, flash=True, edge_coverage=True, stock_mismatch=False):
        directories = {name: root / name for name in ('cpu', 'gpu100', 'gpu150')}
        for directory in directories.values():
            directory.mkdir()

        for number in range(self.frames):
            frame = f'{number:06d}'
            data = bytearray((x + y) % 16 for y in range(self.height) for x in range(self.width))
            if flash and number == 5:
                data = bytearray(value ^ 0x80 for value in data)
            for name in ('cpu', 'gpu100'):
                pixels = bytearray(data)
                if stock_mismatch and name == 'gpu100' and number == 0:
                    pixels[0] ^= 0x01
                self.write_frame(directories[name], frame, pixels)

            expanded = bytearray(data)
            if not edge_coverage:
                expanded = bytearray([expanded[self.width + 1]] * len(expanded))
            self.write_frame(directories['gpu150'], frame, expanded)
        return directories

    def write_frame(self, directory, frame, pixels):
        (directory / f'frame_{frame}.idx').write_bytes(pixels)
        image = Image.frombytes('P', (self.width, self.height), bytes(pixels))
        image.putpalette([component for index in range(256) for component in (index, index, index)])
        image.save(directory / f'frame_{frame}.bmp')

    def test_rain3_requires_broad_flash_and_reports_full_viewport_coverage(self):
        with tempfile.TemporaryDirectory() as temporary:
            directories = self.make_capture(Path(temporary))
            report = validate('brown2', 'rain3', directories['cpu'],
                              directories['gpu100'], directories['gpu150'])
        self.assertEqual(report['cpu_gpu_stock_frames_equal'], self.frames)
        self.assertGreater(report['lightning_max_adjacent_change_fraction'], 0.55)
        self.assertEqual(report['native_zoom150_frames'], self.frames)

    def test_night_does_not_require_rain_lightning(self):
        with tempfile.TemporaryDirectory() as temporary:
            directories = self.make_capture(Path(temporary), flash=False)
            report = validate('green1', 'night', directories['cpu'],
                              directories['gpu100'], directories['gpu150'])
        self.assertEqual(report['lightning_max_adjacent_change_fraction'], 0.0)
        self.assertEqual(report['cpu_gpu_stock_frames_equal'], self.frames)

    def test_rejects_stock_cpu_gpu_mismatch(self):
        with tempfile.TemporaryDirectory() as temporary:
            directories = self.make_capture(Path(temporary), stock_mismatch=True)
            with self.assertRaisesRegex(ValueError, 'stock indexed frame mismatch'):
                validate('brown2', 'rain3', directories['cpu'],
                         directories['gpu100'], directories['gpu150'])

    def test_rejects_flat_expanded_edges(self):
        with tempfile.TemporaryDirectory() as temporary:
            directories = self.make_capture(Path(temporary), edge_coverage=False)
            with self.assertRaisesRegex(ValueError, 'empty/flat expanded viewport edge'):
                validate('green1', 'night', directories['cpu'],
                         directories['gpu100'], directories['gpu150'])


if __name__ == '__main__':
    unittest.main()
