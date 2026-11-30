"""Regression checks for submission cadence, independent of display hardware."""
import unittest

from check_cadence import check


def row(ms=5000, frames=250, ticks=152, between=98, backend="gpu-gl"):
    return (f"CADENCETRACE ms={ms} frames={frames} ticks={ticks} "
            f"between={between} backend={backend}")


class CadenceTest(unittest.TestCase):
    def test_valid_windows(self):
        for backend in ("gpu-gl", "cpu-gl", "cpu-sdl"):
            with self.subTest(backend=backend):
                self.assertEqual(check("noise\n" + row(backend=backend), backend),
                                 [(5000, 250, 152, 98)])

    def test_invalid_windows(self):
        for trace in (row(ms=4999), row(frames=0), row(ticks=0),
                      row(between=251), row(backend="cpu-gl"),
                      row(ticks=149), row(ticks=154), "CADENCETRACE broken", "noise"):
            with self.subTest(trace=trace):
                with self.assertRaises(ValueError):
                    check(trace, "gpu-gl")

    def test_requires_independent_submissions(self):
        for trace in (row(frames=152, between=1), row(between=0),
                      row(frames=151, ticks=150, between=1)):
            with self.subTest(trace=trace):
                with self.assertRaisesRegex(ValueError, "above simulation cadence"):
                    check(trace, "gpu-gl")

    def test_mixed_windows(self):
        slow = row(frames=150, between=0)
        self.assertEqual(len(check(slow + "\n" + row(), "gpu-gl")), 2)
        with self.assertRaises(ValueError):
            check(row() + "\n" + row(backend="cpu-gl"), "gpu-gl")


if __name__ == "__main__":
    unittest.main()
