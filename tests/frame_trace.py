"""Summarize opt-in FRAMETRACE logs; diagnostic timing is not acceptance evidence."""
import argparse
import json
import math
import re
import statistics
from pathlib import Path

FIELDS = ("interval_ms", "step_ms", "draw_ms", "convert_ms", "present_ms")

def parse(text):
    missions = []
    for line_no, line in enumerate(text.splitlines(), 1):
        match = re.search(r"\bFRAMETRACE(?:\s+(.*))?$", line)
        if not match:
            continue
        parts = (match.group(1) or "").split()
        if len(parts) != 9:
            raise ValueError(f"line {line_no}: invalid FRAMETRACE row")
        try:
            seq, tick, ticks = map(int, parts[:3])
            alpha, *times = map(float, parts[3:])
        except ValueError as exc:
            raise ValueError(f"line {line_no}: invalid FRAMETRACE number: {exc}") from exc
        if seq < 1 or ticks < 0 or not 0 <= alpha <= 1 or any(
                not math.isfinite(v) or v < 0 for v in times):
            raise ValueError(f"line {line_no}: invalid FRAMETRACE values")
        if seq == 1:
            missions.append([])
        if not missions or seq != len(missions[-1]) + 1:
            raise ValueError(f"line {line_no}: missing or duplicate frame sequence")
        if seq == 1 and times[0] != 0:
            raise ValueError(f"line {line_no}: first interval must be zero")
        missions[-1].append(dict(seq=seq, tick=tick, ticks=ticks, alpha=alpha,
                                 **dict(zip(FIELDS, times))))
    if not missions:
        raise ValueError("no FRAMETRACE rows")
    return missions

def stats(values):
    if not values:
        return None
    ordered = sorted(values)
    def percentile(p):
        return ordered[max(0, math.ceil(p * len(ordered)) - 1)]
    return dict(count=len(values), median=statistics.median(values),
                p95=percentile(.95), p99=percentile(.99), max=ordered[-1])

def summarize(rows, warmup=0, refresh_hz=None):
    if warmup < 0 or len(rows) <= warmup:
        raise ValueError("invalid warmup or insufficient frames")
    kept = rows[warmup:]
    intervals = [r["interval_ms"] for r in kept if r["seq"] != 1]
    elapsed = sum(intervals)
    if not intervals or elapsed <= 0:
        raise ValueError("insufficient frame interval data")
    timing = {key: stats([r[key] for r in kept]) for key in FIELDS[1:]}
    timing["interval_ms"] = stats(intervals)
    result = dict(frames=len(kept), warmup_frames=warmup,
                  fps=len(intervals)*1000/elapsed,
                  consumed_ticks=sum(r["ticks"] for r in kept),
                  catchup_frames=sum(r["ticks"] > 1 for r in kept),
                  interpolated_frames=sum(0 < r["alpha"] < 1 for r in kept),
                  timings=timing)
    if refresh_hz is not None:
        if not math.isfinite(refresh_hz) or refresh_hz <= 0:
            raise ValueError("invalid refresh rate")
        # Estimate missed refresh intervals; not a hardware present counter.
        result["estimated_missed_refreshes"] = sum(
            max(0, math.floor(v*refresh_hz/1000 + .5)-1) for v in intervals)
        result["assumed_refresh_hz"] = refresh_hz
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("log", type=Path)
    p.add_argument("--warmup", type=int, default=0)
    p.add_argument("--refresh-hz", type=float)
    args = p.parse_args()
    try:
        missions = parse(args.log.read_text(encoding="utf-8", errors="replace"))
        report = dict(provenance="diagnostic-log", missions=[
            summarize(m, args.warmup, args.refresh_hz) for m in missions])
        print(json.dumps(report, indent=2, allow_nan=False))
    except (OSError, ValueError) as e:
        p.error(str(e))

if __name__ == "__main__":
    main()
