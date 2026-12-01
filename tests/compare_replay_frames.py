#!/usr/bin/env python3
"""Screenshot diff of deterministic replays: legacy CPU vs native GPU.

Compares the indexed captures (frame_*.idx, 640x400) that check_gpu_native.cmake
leaves in <dir>/cpu and <dir>/native. For each frame it reports the share of
differing pixels, the whole-frame shift (dx, dy within +-RANGE) that best
aligns the two pictures, and the residual after that shift.

  smooth=0: the pictures must be identical (no shift, no residual).
  smooth=1/2: fine positions may round differently, so a frame passes when its
  best shift is within --max-shift and its residual is at most --max-residual.

Writes <dir>/frame-diff.json and prints a one-line summary per directory.
Pairs (rule): Legacy CPU = Strict GPU and Native CPU = Native GPU are mandatory
(byte-exact). Native GPU vs Legacy CPU is informational only: --edge 1 --report-only
accepts differing pixels only where the other picture has the same value within
1 px (object edges); a whole-frame shift or interior differences show up as
unexplained pixels.

Usage: compare_replay_frames.py [--exact] [--ref DIR] [--test DIR] [--edge N]
       [--report-only] [--max-shift N] [--max-residual F] DIR...
"""
import argparse
import json
import pathlib
import sys

import numpy as np

W, H = 640, 400
RANGE = 3


def load(path):
    data = np.frombuffer(path.read_bytes(), dtype=np.uint8)
    if data.size != W * H:
        raise ValueError(f"{path}: {data.size} bytes, expected {W * H}")
    return data.reshape(H, W)


def compare(a, b):
    m = RANGE
    inner = b[m:H - m, m:W - m]
    best = None
    for dy in range(-m, m + 1):
        for dx in range(-m, m + 1):
            shifted = a[m + dy:H - m + dy, m + dx:W - m + dx]
            share = float(np.count_nonzero(shifted != inner)) / inner.size
            if best is None or share < best[0] or (share == best[0] and abs(dx) + abs(dy) < abs(best[1]) + abs(best[2])):
                best = (share, dx, dy)
    direct = float(np.count_nonzero(a != b)) / a.size
    return direct, best


def edge_unexplained(a, b, n):
    """Share of pixels of a that differ from b and have no equal b pixel within n px."""
    ok = np.zeros(a.shape, dtype=bool)
    for dy in range(-n, n + 1):
        for dx in range(-n, n + 1):
            sh = np.roll(np.roll(b, dy, axis=0), dx, axis=1)
            ok |= sh == a
    return float(np.count_nonzero(~ok)) / a.size


def check_dir(root, exact, max_shift, max_residual, ref="cpu", test="native", edge=0, report_only=False):
    cpu = sorted((root / ref).glob("frame_*.idx"))
    rows, failures = [], []
    for c in cpu:
        n = root / test / c.name
        if not n.exists():
            failures.append(f"{c.name}: missing native capture")
            continue
        if edge:
            un = edge_unexplained(load(c), load(n), edge)
            direct = float(np.count_nonzero(load(c) != load(n))) / (W * H)
            rows.append({"frame": c.name, "diff": round(direct, 5), "dx": 0, "dy": 0, "residual": round(un, 5)})
            if un > 0:
                failures.append(f"{c.name}: diff={direct:.4f}, {un:.5f} unexplained beyond {edge} px")
            continue
        direct, (residual, dx, dy) = compare(load(c), load(n))
        row = {"frame": c.name, "diff": round(direct, 5), "dx": dx, "dy": dy, "residual": round(residual, 5)}
        rows.append(row)
        if exact:
            bad = direct > 0
        else:
            bad = max(abs(dx), abs(dy)) > max_shift or residual > max_residual
        if bad:
            failures.append(f"{c.name}: diff={direct:.4f} shift=({dx},{dy}) residual={residual:.4f}")
    if len(rows) < 2:
        failures.append("fewer than two frame pairs")
    shifted = sum(1 for r in rows if r["dx"] or r["dy"])
    summary = {
        "frames": len(rows),
        "identical": sum(1 for r in rows if r["diff"] == 0),
        "shifted": shifted,
        "worst_residual": max((r["residual"] for r in rows), default=None),
        "mode": (f"edge<={edge}px" if edge else "exact" if exact else f"shift<={max_shift},residual<={max_residual}") + f" ({ref} vs {test})",
        "failures": failures,
    }
    (root / "frame-diff.json").write_text(json.dumps({"summary": summary, "frames": rows}, indent=1))
    print(f"{root.name}: {summary['frames']} frames, {summary['identical']} identical, "
          f"{shifted} shifted, worst residual {summary['worst_residual']}, "
          f"{'FAIL' if failures and not report_only else ('REPORT' if failures else 'PASS')} ({summary['mode']})")
    for f in failures[:10]:
        print("  " + f)
    return report_only or not failures


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--exact", action="store_true")
    p.add_argument("--max-shift", type=int, default=1)
    p.add_argument("--max-residual", type=float, default=0.08)
    p.add_argument("--ref", default="cpu")
    p.add_argument("--test", default="native")
    p.add_argument("--edge", type=int, default=0)
    p.add_argument("--report-only", action="store_true")
    p.add_argument("dirs", nargs="+", type=pathlib.Path)
    args = p.parse_args()
    ok = all([check_dir(d, args.exact, args.max_shift, args.max_residual, args.ref, args.test, args.edge, args.report_only) for d in args.dirs])
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
