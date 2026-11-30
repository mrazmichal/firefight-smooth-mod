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


INPUT = re.compile(
    r"zoom=(\d+) rect=(\d+),(\d+),(\d+),(\d+) "
    r"dst=(\d+),(\d+),(\d+),(\d+) drawable=(\d+),(\d+) window=(\d+),(\d+)"
)


def check_input(text, require_hidpi=False):
    """Stock-aspect lifecycle only; validate every submitted input viewport."""
    count = hidpi = 0
    for line in text.splitlines():
        if "INPUTVIEWTRACE " not in line:
            continue
        match = INPUT.fullmatch(line.split("INPUTVIEWTRACE ", 1)[1].strip())
        if not match:
            raise ValueError("malformed INPUTVIEWTRACE")
        z, l, t, r, b, x, y, dw, dh, ow, oh, ww, wh = map(int, match.groups())
        if not 100 <= z <= 150 or min(dw, dh, ow, oh, ww, wh) <= 0:
            raise ValueError("invalid input geometry")
        if x + dw > ow or y + dh > oh or x != (ow - dw) // 2 or y != (oh - dh) // 2:
            raise ValueError("uncentered or out-of-bounds destination")
        if ow * 5 <= oh * 8:
            fits = dw == ow and ow * 5 // 8 - 1 <= dh <= ow * 5 // 8
        else:
            fits = dh == oh and oh * 8 // 5 - 1 <= dw <= oh * 8 // 5
        if not fits:
            raise ValueError("incorrect input destination aspect")
        # Independent rational oracle. Round expanded world dimensions
        # first (320x200 stock); retain fractional edges until conversion
        # from physical pixels to logical window points.
        ew, eh = (320 * z + 50) // 100, (200 * z + 50) // 100
        def edge(offset, length, expanded, stock, output, window, end):
            den = 2 * expanded
            return (offset * den + length * (expanded + (stock if end else -stock))) * window // (output * den)
        expected = (
            edge(x, dw, ew, 320, ow, ww, False),
            edge(y, dh, eh, 200, oh, wh, False),
            edge(x, dw, ew, 320, ow, ww, True),
            edge(y, dh, eh, 200, oh, wh, True),
        )
        if (l, t, r, b) != expected or not (0 <= l < r <= ww and 0 <= t < b <= wh):
            raise ValueError(f"incorrect input rect: {(l, t, r, b)} != {expected}")
        count += 1
        hidpi += (ow, oh) != (ww, wh)
    if not count:
        raise ValueError("no input viewport submissions")
    if require_hidpi and not hidpi:
        raise ValueError("no non-1x drawable/window submissions")
    return count, hidpi



def check_paired(text):
    """Match each native resize report to its immediately preceding input submission."""
    pending = None
    count = 0
    for line in text.splitlines():
        if "INPUTVIEWTRACE " in line:
            match = INPUT.fullmatch(line.split("INPUTVIEWTRACE ", 1)[1].strip())
            if not match:
                raise ValueError("malformed INPUTVIEWTRACE")
            values = tuple(map(int, match.groups()))
            pending = (values[9:11], values[7:9])
        elif "RESIZETRACE " in line:
            match = ROW.fullmatch(line.split("RESIZETRACE ", 1)[1].strip())
            if not match:
                raise ValueError("malformed RESIZETRACE")
            values = tuple(map(int, match.groups()))
            if pending is None:
                raise ValueError("resize without preceding input submission")
            if pending != (values[:2], values[2:4]):
                raise ValueError("resize/input geometry mismatch")
            pending = None
            count += 1
    if not count:
        raise ValueError("no paired resize submissions")
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--require-hidpi", action="store_true", help="require at least one non-1x input submission")
    args = parser.parse_args()
    try:
        text = args.log.read_text(encoding="utf-8", errors="replace")
        for w, h, tw, th, g in check(text):
            print(f"{w}x{h} -> {tw}x{th}, generation {g}")
        count, hidpi = check_input(text, args.require_hidpi)
        print(f"Paired resize submissions: {check_paired(text)}")
        print(f"Input viewports: {count}; non-1x: {hidpi}")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
