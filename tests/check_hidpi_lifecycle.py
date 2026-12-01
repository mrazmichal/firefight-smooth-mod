#!/usr/bin/env python3
"""Validate authentic 2x Wayland SDL lifecycle geometry from HIDPITRACE."""

import argparse
import re
from pathlib import Path


TRACE = re.compile(
    r"stage=(\w+) window=(\d+)x(\d+) drawable=(\d+)x(\d+) "
    r"target=(\d+)x(\d+) generation=(\d+) legacy=(\d+) seed=(\d+) "
    r"readback=(\d+) uploaded=(\d+) readpixels=(\d+)"
)
REQUIRED = ("initial", "fullscreen", "resized", "minimized", "restored", "letterboxed")


def fitted(draw_w, draw_h):
    if draw_w * 5 <= draw_h * 8:
        return draw_w, draw_w * 5 // 8
    return draw_h * 8 // 5, draw_h


def check(text):
    rows = {}
    complete = False
    for line in text.splitlines():
        if "HIDPITRACE " not in line:
            continue
        payload = line.split("HIDPITRACE ", 1)[1].strip()
        if payload == "stage=complete":
            complete = True
            continue
        match = TRACE.fullmatch(payload)
        if not match:
            raise ValueError(f"malformed HIDPITRACE: {payload}")
        (stage, win_w, win_h, draw_w, draw_h, target_w, target_h,
         generation, legacy, seed, readback, uploaded, readpixels) = match.groups()
        row = tuple(map(int, (win_w, win_h, draw_w, draw_h, target_w, target_h,
                              generation, legacy, seed, readback, uploaded, readpixels)))
        (win_w, win_h, draw_w, draw_h, target_w, target_h,
         generation, legacy, seed, readback, uploaded, readpixels) = row
        if stage in rows:
            raise ValueError(f"duplicate lifecycle stage: {stage}")
        rows[stage] = row
        if any(row[7:]) or min(win_w, win_h, target_w, target_h, generation) <= 0:
            raise ValueError(f"invalid generation/target/transfers at {stage}")
        if stage == "minimized":
            # Some SDL/Wayland versions return a zero drawable after minimize;
            # the last valid target must still be retained for restoration.
            if (draw_w, draw_h) != (0, 0) and (draw_w != 2 * win_w or draw_h != 2 * win_h):
                raise ValueError("minimized drawable is neither zero nor true 2x")
            continue
        if draw_w != 2 * win_w or draw_h != 2 * win_h:
            raise ValueError(f"not an authentic 2x window/drawable at {stage}")
        if (target_w, target_h) != fitted(draw_w, draw_h):
            raise ValueError(f"wrong 8:5 target at {stage}: {draw_w}x{draw_h} -> {target_w}x{target_h}")
    missing = [stage for stage in REQUIRED if stage not in rows]
    if missing:
        raise ValueError(f"missing lifecycle stages: {', '.join(missing)}")
    if not complete:
        raise ValueError("missing HIDPITRACE completion marker")
    if rows["resized"][6] <= rows["fullscreen"][6]:
        raise ValueError("resize did not create a new drawable generation")
    if rows["letterboxed"][6] <= rows["restored"][6]:
        raise ValueError("post-restore letterbox resize did not create a new generation")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        rows = check(args.log.read_text(encoding="utf-8", errors="replace"))
        for stage in REQUIRED:
            win_w, win_h, draw_w, draw_h, target_w, target_h, generation, *_ = rows[stage]
            print(f"{stage}: window={win_w}x{win_h} drawable={draw_w}x{draw_h} "
                  f"target={target_w}x{target_h} generation={generation}")
        print("2x Wayland HiDPI lifecycle: PASS")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
