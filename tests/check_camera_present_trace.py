"""Validate a single uninterrupted mission's completed presentation trace.

Serial gaps are allowed: non-gameplay submissions are deliberately unlogged.
This establishes tick/phase association, not correspondence to external video.
"""
import argparse
import re
import unittest
from decimal import Decimal
from pathlib import Path

ROW = re.compile(r"serial=(\d+) tick=(\d+) alpha=(\d+\.\d{6}) time=(\d+\.\d{6}) backend=(cpu-sdl|cpu-gl|gpu-gl)")
BACKENDS = ("cpu-sdl", "cpu-gl", "gpu-gl")


def check(text, backend):
    if backend not in BACKENDS:
        raise ValueError("unsupported expected backend")
    rows = []
    phases = {}
    for number, line in enumerate(text.splitlines(), 1):
        marker = re.search(r"\bCAMERAPRESENTTRACE\b(.*)$", line)
        if not marker:
            continue
        row = ROW.fullmatch(marker[1].strip())
        if not row:
            raise ValueError(f"line {number}: malformed CAMERAPRESENTTRACE")
        serial, tick, alpha, time, actual = row.groups()
        serial, tick = int(serial), int(tick)
        alpha, time = Decimal(alpha), Decimal(time)
        if actual != backend or not 0 <= alpha <= 1:
            raise ValueError(f"line {number}: invalid backend or phase")
        if rows:
            ps, pt, pa, ptime = rows[-1]
            if serial <= ps or tick < pt or time < ptime:
                raise ValueError(f"line {number}: nonmonotonic serial, tick or time")
        rows.append((serial, tick, alpha, time))
        phases.setdefault(tick, set()).add(alpha)
    if len(phases) < 2:
        raise ValueError("need presentations from multiple ticks")
    if not any(len(values) > 1 and any(0 < a < 1 for a in values)
               for values in phases.values()):
        raise ValueError("no distinct fractional phases within one tick")
    if rows[-1][3] <= rows[0][3]:
        raise ValueError("no elapsed presentation time")
    return rows


class PresentationTraceTest(unittest.TestCase):
    good = (
        "log CAMERAPRESENTTRACE serial=10 tick=2 alpha=0.250000 time=12.000000 backend=gpu-gl\n"
        "CAMERAPRESENTTRACE serial=11 tick=2 alpha=0.750000 time=12.016000 backend=gpu-gl\n"
        "CAMERAPRESENTTRACE serial=15 tick=3 alpha=0.100000 time=12.033000 backend=gpu-gl\n"
    )

    def test_backends(self):
        for backend in BACKENDS:
            with self.subTest(backend=backend):
                self.assertEqual(len(check(self.good.replace("gpu-gl", backend), backend)), 3)

    def test_serial_gap_and_equal_rounded_time(self):
        rows = check(self.good.replace("12.016000", "12.000000"), "gpu-gl")
        self.assertEqual([r[0] for r in rows], [10, 11, 15])

    def test_invalid_metadata(self):
        for old, new in (("serial=11", "serial=10"), ("serial=11", "serial=9"),
                         ("tick=3", "tick=1"), ("12.016000", "11.999999"),
                         ("alpha=0.250000", "alpha=1.250000"),
                         ("alpha=0.250000", "alpha=nan"),
                         ("backend=gpu-gl", "backend=indexed-gl"),
                         ("backend=gpu-gl", "backend=cpu-gl"),
                         ("serial=10", "serial=-1"),
                         ("time=12.033000", "time=12.033000 extra")):
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                check(self.good.replace(old, new), "gpu-gl")

    def test_insufficient_evidence(self):
        for bad in ("", self.good.replace("tick=3", "tick=2"),
                    self.good.replace("0.750000", "0.250000"),
                    self.good.replace("0.250000", "0.000000").replace("0.750000", "1.000000"),
                    self.good.replace("12.016000", "12.000000").replace("12.033000", "12.000000")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                check(bad, "gpu-gl")

    def test_ignores_draw_only_trace(self):
        with self.assertRaises(ValueError):
            check(self.good.replace("CAMERAPRESENTTRACE", "CAMERATRACE"), "gpu-gl")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("backend", choices=BACKENDS)
    args = parser.parse_args()
    try:
        rows = check(args.log.read_text(), args.backend)
        print(f"{args.backend}: {len(rows)} completed presentations validated")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
