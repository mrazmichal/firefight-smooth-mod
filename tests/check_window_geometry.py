"""Check stock-aspect native drawable geometry, independent of logical window size."""
import argparse
import re
from pathlib import Path

ROW = re.compile(
    r"drawable=(\d+)x(\d+) target=(\d+)x(\d+) generation=(\d+) "
    r"legacy=(\d+) seed=(\d+) readback=(\d+) uploaded=(\d+) readpixels=(\d+)"
)


def check(text):
    rows = []
    for line in text.splitlines():
        if "RESIZETRACE " not in line:
            continue
        match = ROW.fullmatch(line.split("RESIZETRACE ", 1)[1].strip())
        if not match:
            raise ValueError("malformed RESIZETRACE")
        w, h, tw, th, generation, *transfers = map(int, match.groups())
        if min(w, h, tw, th, generation) <= 0 or any(transfers):
            raise ValueError("invalid drawable, target, generation or transfers")
        # Independent rational 8:5 fit; allow one pixel of truncation on
        # the non-limiting axis, not arbitrary undersizing or stretching.
        if w * 5 <= h * 8:
            fits = tw == w and w * 5 // 8 - 1 <= th <= w * 5 // 8
        else:
            fits = th == h and h * 8 // 5 - 1 <= tw <= h * 8 // 5
        if not fits:
            raise ValueError(f"incorrect aspect fit: {w}x{h} -> {tw}x{th}")
        if rows:
            pw, ph, ptw, pth, pg = rows[-1]
            if generation < pg or ((tw, th) != (ptw, pth) and generation == pg):
                raise ValueError("stale target generation")
        rows.append((w, h, tw, th, generation))
    if not rows:
        raise ValueError("no resize submissions")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        for w, h, tw, th, g in check(args.log.read_text(encoding="utf-8", errors="replace")):
            print(f"{w}x{h} -> {tw}x{th}, generation {g}")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
