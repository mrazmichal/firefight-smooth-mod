"""Validate frame-owned prediction eligibility in gameplay diagnostic logs."""
import argparse
import re
import unittest
from pathlib import Path

ROW = re.compile(r"tick=(\d+) paused=([01]) menu=([01]) focused=([01]) forecast=([01])")


def check(text):
    seen = set()
    count = 0
    for number, line in enumerate(text.splitlines(), 1):
        marker = re.search(r"\bPREDRESETTRACE\b(.*)$", line)
        if not marker:
            continue
        row = ROW.fullmatch(marker[1].strip())
        if not row:
            raise ValueError(f"line {number}: malformed PREDRESETTRACE")
        tick, paused, menu, focused, forecast = map(int, row.groups())
        count += 1
        if forecast and (paused or menu or not focused):
            raise ValueError(f"line {number}: stale forecast at tick {tick}")
        if forecast:
            seen.add("active")
        if paused and not menu and focused:
            seen.add("pause")
        if menu and focused:
            seen.add("menu")
        if not focused and not paused and not menu:
            seen.add("unfocused")
    missing = {"active", "pause", "menu", "unfocused"} - seen
    if missing:
        raise ValueError("missing states: " + ", ".join(sorted(missing)))
    return count


class PredictionResetTraceTests(unittest.TestCase):
    good = ("PREDRESETTRACE tick=1 paused=0 menu=0 focused=1 forecast=1\n"
            "PREDRESETTRACE tick=2 paused=1 menu=0 focused=1 forecast=0\n"
            "PREDRESETTRACE tick=2 paused=0 menu=1 focused=1 forecast=0\n"
            "PREDRESETTRACE tick=3 paused=0 menu=0 focused=0 forecast=0\n")

    def test_valid(self):
        self.assertEqual(check(self.good), 4)

    def test_stale(self):
        for index in (1, 2, 3):
            lines = self.good.splitlines()
            lines[index] = lines[index].replace("forecast=0", "forecast=1")
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, "stale forecast"):
                check("\n".join(lines))

    def test_missing(self):
        for index in range(4):
            lines = self.good.splitlines()
            del lines[index]
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, "missing states"):
                check("\n".join(lines))

    def test_malformed(self):
        for row in ("PREDRESETTRACE", "PREDRESETTRACE tick=4 paused=2 menu=0 focused=1 forecast=0"):
            with self.subTest(row=row), self.assertRaisesRegex(ValueError, "malformed"):
                check(self.good + row)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        print(f"{check(args.log.read_text())} prediction eligibility samples verified")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
