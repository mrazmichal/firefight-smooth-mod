"""Validate timed CADENCETRACE windows; not a physical display measurement."""
import argparse
import re
from pathlib import Path

ROW = re.compile(r"ms=(\d+) frames=(\d+) ticks=(\d+) between=(\d+) backend=(\S+)")


def check(text, expected):
    windows = []
    for line in text.splitlines():
        marker = re.search(r"\bCADENCETRACE\b(.*)$", line)
        if not marker:
            continue
        row = ROW.fullmatch(marker[1].strip())
        if not row:
            raise ValueError("malformed CADENCETRACE row")
        ms, frames, ticks, between = map(int, row.groups()[:4])
        if (row[5] != expected or ms < 5000 or ticks == 0 or
                frames == 0 or between > frames):
            raise ValueError(f"invalid cadence window: {row[0]}")
        # Allow one tick at each boundary of the measured wall-clock interval.
        if abs(ticks - ms / 33) > 2:
            raise ValueError(f"simulation cadence differs from 33 ms: {row[0]}")
        windows.append((ms, frames, ticks, between))
    if not windows:
        raise ValueError("no complete CADENCETRACE windows")
    if not any(frames > ticks and between > 0 and frames * 33 > ms
               for ms, frames, ticks, between in windows):
        raise ValueError("no window demonstrates rendering above simulation cadence")
    return windows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("backend")
    args = parser.parse_args()
    try:
        for ms, frames, ticks, between in check(args.log.read_text(), args.backend):
            print(f"{args.backend}: {ms} ms, {frames} frames, {ticks} ticks, "
                  f"{between} between, {frames * 1000 / ms:.2f} submissions/s, "
                  f"{ticks * 1000 / ms:.2f} ticks/s")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
