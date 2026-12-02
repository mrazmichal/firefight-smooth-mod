"""Validate the followed ship's logged legacy projection, not framebuffer pixels."""
import argparse
import re
import unittest
from pathlib import Path

ROW = re.compile(r"tick=(\d+) alpha=(\d+\.\d+) native=([01]) scale=(\d+) "
                 r"relative16=(-?\d+),(-?\d+) legacy=(-?\d+),(-?\d+)")


def check(text, native):
    rows = []
    for line in text.splitlines():
        marker = re.search(r"\bCAMERATRACE\b(.*)$", line)
        if not marker:
            continue
        row = ROW.fullmatch(marker[1].strip())
        if not row:
            raise ValueError("malformed CAMERATRACE row")
        tick, alpha, backend, scale, rx, ry, px, py = row.groups()
        tick, backend, scale, rx, ry, px, py = map(int, (tick, backend, scale, rx, ry, px, py))
        if backend != native or scale not in (2, 4, 6, 8) or not 0 <= float(alpha) <= 1:
            raise ValueError(f"invalid projection metadata: {row[0]}")
        if (px, py) != (rx * scale // 65536, ry * scale // 65536):
            raise ValueError(f"legacy projection mismatch: {row[0]}")
        rows.append((tick, float(alpha), rx, ry))
    if len({r[0] for r in rows}) < 2:
        raise ValueError("need samples from multiple ticks")
    if not any(0 < r[1] < 1 for r in rows):
        raise ValueError("no fractional interpolation sample")
    if not any(rx % 65536 or ry % 65536 for _, _, rx, ry in rows):
        raise ValueError("no fractional relative position")
    phases = {}
    for tick, alpha, _, _ in rows:
        phases.setdefault(tick, set()).add(alpha)
    if not any(len(values) > 1 for values in phases.values()):
        raise ValueError("no distinct interpolation phases within one tick")
    return rows


class CameraTraceTest(unittest.TestCase):
    good = ("log CAMERATRACE tick=10 alpha=0.250000 native=1 scale=2 relative16=-1,98304 legacy=-1,3\n"
            "CAMERATRACE tick=11 alpha=0.750000 native=1 scale=8 relative16=8192,-8193 legacy=1,-2\n"
            "CAMERATRACE tick=11 alpha=0.875000 native=1 scale=8 relative16=8192,-8193 legacy=1,-2\n")

    def test_valid(self):
        self.assertEqual(len(check(self.good, 1)), 3)

    def test_cpu(self):
        self.assertEqual(len(check(self.good.replace("native=1", "native=0"), 0)), 3)

    def test_invalid(self):
        for old, new in [("native=1", "native=0"), ("scale=2", "scale=3"),
                         ("legacy=-1,3", "legacy=0,3"), ("legacy=1,-2", "legacy=1,-1"),
                         ("alpha=0.250000", "alpha=1.250000"), ("tick=11", "tick=10"),
                         ("relative16=", "relative="), ("legacy=-1,3", "legacy=-1,3 extra")]:
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                check(self.good.replace(old, new), 1)

    def test_no_distinct_phases_within_tick(self):
        for text in ("\n".join(self.good.splitlines()[:2]),
                     self.good.replace("0.875000", "0.750000")):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "within one tick"):
                check(text, 1)

    def test_no_samples(self):
        with self.assertRaises(ValueError):
            check("unrelated output", 1)

    def test_no_interpolation(self):
        with self.assertRaisesRegex(ValueError, "interpolation"):
            check(self.good.replace("0.250000", "0.000000").replace("0.750000", "1.000000").replace("0.875000", "1.000000"), 1)

    def test_no_fractional_position(self):
        text = self.good.replace("-1,98304 legacy=-1,3", "0,65536 legacy=0,2")
        text = text.replace("8192,-8193 legacy=1,-2", "65536,-65536 legacy=8,-8")
        with self.assertRaisesRegex(ValueError, "fractional relative"):
            check(text, 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("backend", choices=("cpu", "gpu"))
    args = parser.parse_args()
    try:
        rows = check(args.log.read_text(), int(args.backend == "gpu"))
        print(f"{args.backend}: {len(rows)} projection samples verified")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
