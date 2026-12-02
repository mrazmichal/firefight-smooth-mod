"""Synthetic independent translations for the offline regional diagnostic."""
import argparse
import unittest
from unittest.mock import patch

import cv2
import numpy as np
from review_gameplay_motion import relative_motion, parse_region, review_regions

SUBJECT = (24, 24, 80, 80)
REFERENCE = (152, 24, 80, 80)


def frame(subject=(0, 0), reference=(0, 0), blank=False):
    rng = np.random.default_rng(42)
    image = np.zeros((144, 256), np.uint8)
    for (x, y, w, h), (dx, dy) in ((SUBJECT, subject), (REFERENCE, reference)):
        texture = rng.integers(30, 240, (48, 48), dtype=np.uint8)
        if blank and x == SUBJECT[0]:
            continue
        image[y+16+dy:y+64+dy, x+16+dx:x+64+dx] = texture
    return image


class RegionalMotionTest(unittest.TestCase):
    def assert_motion(self, result, dx, dy):
        self.assertIsNotNone(result)
        self.assertGreaterEqual(result['subject_tracks'], 4)
        self.assertGreaterEqual(result['reference_tracks'], 4)
        self.assertAlmostEqual(result['relative_dx'], dx, delta=.15)
        self.assertAlmostEqual(result['relative_dy'], dy, delta=.15)

    def test_common_translation(self):
        for dx, dy in ((3, -2), (-4, 3), (0, 0)):
            with self.subTest(dx=dx, dy=dy):
                self.assert_motion(relative_motion(frame(), frame((dx, dy), (dx, dy)), SUBJECT, REFERENCE), 0, 0)

    def test_independent_translation(self):
        for a, b in (((4, -2), (1, 2)), ((-3, 4), (2, -1))):
            with self.subTest(subject=a, reference=b):
                self.assert_motion(relative_motion(frame(), frame(a, b), SUBJECT, REFERENCE), a[0]-b[0], a[1]-b[1])

    def test_missing_features(self):
        self.assertIsNone(relative_motion(frame(blank=True), frame(blank=True), SUBJECT, REFERENCE))

    def test_invalid_regions(self):
        for region in ((-1, 0, 10, 10), (250, 0, 20, 20), (0, 0, 0, 10), SUBJECT):
            with self.subTest(region=region), self.assertRaises(ValueError):
                relative_motion(frame(), frame(), SUBJECT, region)

    def test_parse_region(self):
        self.assertEqual(parse_region('24,24,80,80'), SUBJECT)
        for value in ('1,2,3', '-1,2,3,4', '1,2,0,4', 'x,2,3,4'):
            with self.subTest(value=value), self.assertRaises(argparse.ArgumentTypeError):
                parse_region(value)

    def test_interval(self):
        class Capture:
            def __init__(self):
                self.frames = iter([frame(), frame(), frame((3, 0), (1, 0))])
                self.released = False
            def isOpened(self):
                return True
            def read(self):
                image = next(self.frames, None)
                return (False, None) if image is None else (True, cv2.cvtColor(image, cv2.COLOR_GRAY2BGR))
            def release(self):
                self.released = True
        capture = Capture()
        with patch('review_gameplay_motion.cv2.VideoCapture', return_value=capture):
            result = review_regions('unused', SUBJECT, REFERENCE, 1, 1)
        self.assertTrue(capture.released)
        self.assertEqual(result['tracked_pairs'], 1)
        self.assertEqual(result['samples'][0]['frame'], 2)
        self.assert_motion(result['samples'][0], 2, 0)


if __name__ == '__main__':
    unittest.main()
