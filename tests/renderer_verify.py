"""R10 runner. Python 3 standard library only; no implicit golden updates."""
import argparse
import hashlib
import json
import math
import platform
import statistics
import subprocess
import re
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEMOS = ["level1", "level2", "level3", "level4", "level1C", "level2C", "level3C", "level4C",
         "gray1", "net3", "green3", "gray2"]
RESOLUTIONS = [(1920, 1080), (2560, 1440), (3840, 2160)]
TIMINGS = ["frame_ms", "simulation_ms", "cpu_render_ms", "gpu_render_ms", "present_ms", "vsync_ms"]
COUNTERS = ["uploaded_bytes", "readback_bytes", "copied_bytes", "draw_calls",
            "whole_frame_uploads", "whole_frame_readbacks", "atlas_misses", "dropped_frames"]

def stats(values):
    if not values or any(type(v) not in (int, float) or not math.isfinite(v) or v < 0 for v in values):
        raise ValueError("invalid timing samples")
    ordered = sorted(values)
    return {"median": statistics.median(ordered),
            "p95": ordered[math.ceil(.95 * len(ordered)) - 1],
            "p99": ordered[math.ceil(.99 * len(ordered)) - 1], "n": len(ordered)}

def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def run(command, cwd, timeout=300):
    start = time.perf_counter()
    p = subprocess.run(command, cwd=cwd, capture_output=True, text=True,
                       errors="replace", timeout=timeout)
    return p.returncode, p.stdout + "\n" + p.stderr, time.perf_counter() - start

def demo_arg(name):
    return name if name.startswith("level") else "!" + str(ROOT / "tests/demos" / (name + ".rec"))

def cpu(args, out):
    rows = []
    cases = [(d, 1, 0, 0, 1, 1) for d in DEMOS]
    cases += [(d, k, wide, smooth, fill, cadence)
              for d in ("level1", "green3") for k in (1, 2, 3, 4)
              for wide, smooth, fill, cadence in ((0, 0, 0, 1), (1200, 1, 1, 1), (1200, 2, 1, 10), (0, 2, 0, 0))]
    for i, (d, k, wide, smooth, fill, cadence) in enumerate(cases):
        pref = out / ("pref-%03d" % i)
        command = [str(args.exe), "--data", str(ROOT / "data"), "--pref", str(pref),
                   "--headless", "--fast", "--demo", demo_arg(d), "gl=0",
                   f"scale={k}", f"widescreen={wide}", f"smooth={smooth}", f"fill={fill}",
                   f"mission_render_every={cadence}"]
        durations = []
        commands = []
        for repeat in range(args.repeat):
            command[4] = str(pref) + "-" + str(repeat)
            commands.append(command.copy())
            code, log, elapsed = run(command, ROOT)
            (out / f"cpu-{i}-{repeat}.log").write_text(log, encoding="utf-8")
            if code or "in sync to the end" not in log or "without object_deleted" in log:
                rows.append({"commands": commands, "status": "fail", "exit": code})
                break
            durations.append(elapsed)
        else:
            rows.append({"commands": commands, "status": "pass", "process_seconds": stats(durations)})
    return rows

def sha256(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value) is not None

def compare(cpu_path, gpu_path, *, allow_synthetic=False):
    a, b = (json.loads(Path(p).read_text()) for p in (cpu_path, gpu_path))
    for data, backend in ((a, "cpu"), (b, "gpu")):
        if data.get("synthetic") is not False and not (allow_synthetic and data.get("synthetic") is True):
            raise ValueError("real trace provenance not declared")
        if data.get("actual_backend") != backend or data.get("fallback") is not False:
            raise ValueError("backend not proven: " + backend)
        if backend == "gpu" and (data.get("strict") is not True or data.get("gpu_gameplay") is not True):
            raise ValueError("strict GPU gameplay not proven")
        if not data.get("hardware") or not data.get("conditions"):
            raise ValueError("missing hardware/conditions")
        frames = data["frames"]
        if not frames or any(type(f["tick"]) is not int or not f["checksum"] for f in frames):
            raise ValueError("missing checksum trace")
        if any(y["tick"] <= x["tick"] for x, y in zip(frames, frames[1:])):
            raise ValueError("trace ticks must increase")
        stats([f["frame_ms"] for f in frames])
    if a["hardware"] != b["hardware"]:
        raise ValueError("different hardware")
    if a.get("synthetic") != b.get("synthetic"):
        raise ValueError("mixed trace provenance")
    if a["conditions"] != b["conditions"]:
        raise ValueError("different test conditions")
    if [(f["tick"], f["checksum"]) for f in a["frames"]] != [(f["tick"], f["checksum"]) for f in b["frames"]]:
        raise ValueError("simulation mismatch")
    required = ("mode", "scene", "input_sha256", "drawable_width", "drawable_height",
                "scale", "smooth", "fill", "cadence", "vsync", "warmup_ticks", "first_tick", "last_tick")
    conditions = a["conditions"]
    if any(key not in conditions for key in required):
        raise ValueError("incomplete conditions")
    if a["frames"][0]["tick"] != conditions["first_tick"] or a["frames"][-1]["tick"] != conditions["last_tick"]:
        raise ValueError("trace does not cover declared range")
    if not sha256(conditions["input_sha256"]):
        raise ValueError("invalid input hash")
    if any(type(conditions[k]) is not int or conditions[k] <= 0 for k in ("drawable_width", "drawable_height", "cadence")):
        raise ValueError("invalid drawable or cadence")
    if any(type(conditions[k]) is not int or conditions[k] < 0 for k in ("first_tick", "last_tick", "warmup_ticks")):
        raise ValueError("invalid tick range")
    expected = list(range(conditions["first_tick"], conditions["last_tick"] + 1, conditions["cadence"]))
    if [f["tick"] for f in a["frames"]] != expected:
        raise ValueError("missing sampled ticks")
    mode = conditions["mode"]
    if mode not in ("parity", "smooth"):
        raise ValueError("unknown mode")
    if mode == "parity":
        for field in ("indexed_sha256", "rgba_sha256"):
            x, y = a.get("captures", {}), b.get("captures", {})
            points = conditions.get("capture_points", [])
            if not points or len(set(points)) != len(points) or set(points) != x.keys() or x.keys() != y.keys() or any(not sha256(x[k].get(field)) or x[k][field] != y[k].get(field) for k in x):
                raise ValueError("capture mismatch: " + field)
    for f in b["frames"]:
        for key in COUNTERS:
            if type(f.get(key)) is not int or f[key] < 0:
                raise ValueError("missing or invalid counter: " + key)
        if f["whole_frame_uploads"] or f["whole_frame_readbacks"]:
            raise ValueError("recurring whole-frame transfer")
        if not f["draw_calls"]:
            raise ValueError("no GPU draw evidence")
    return {"status": "synthetic-pass" if a["synthetic"] else "pass" if mode == "parity" else "visual-validation-required",
            "timings": {backend: {key: stats([f[key] for f in data["frames"]])
                                  if all(f.get(key) is not None for f in data["frames"]) else None
                                  for key in TIMINGS}
                        for backend, data in (("cpu", a), ("gpu", b))}}

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["cpu", "compare", "selftest", "matrix"])
    p.add_argument("--exe", type=Path)
    p.add_argument("--out", type=Path)
    p.add_argument("--repeat", type=int, default=3)
    p.add_argument("--cpu-trace", type=Path)
    p.add_argument("--gpu-trace", type=Path)
    args = p.parse_args()
    if args.mode == "selftest":
        assert stats([1, 2, 3, 4]) == {"median": 2.5, "p95": 4, "p99": 4, "n": 4}
        try:
            stats([float("nan")])
        except ValueError:
            pass
        else:
            raise AssertionError("NaN accepted")
        return 0
    if args.mode == "matrix":
        print(json.dumps([{"width": w, "height": h, "scale": k, "smooth": s,
                           "fill": f, "widescreen": wide, "cadence": c}
                          for w, h in RESOLUTIONS for k in (1, 2, 3, 4)
                          for s in (0, 1, 2) for f in (0, 1) for wide in (0, 1200)
                          for c in (1, 10)], indent=2))
        return 0
    if not args.out:
        p.error("--out required")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    report = {"platform": platform.platform(), "machine": platform.machine(),
              "processor": platform.processor(), "repeat": args.repeat, "mode": args.mode}
    try:
        if args.mode == "cpu":
            if not args.exe or args.repeat < 3:
                raise ValueError("--exe and at least three repeats required")
            args.exe = args.exe.resolve()
            report["executable_sha256"] = digest(args.exe)
            report["cases"] = cpu(args, out)
            report["status"] = "pass" if all(r["status"] == "pass" for r in report["cases"]) else "fail"
        else:
            if not args.cpu_trace or not args.gpu_trace:
                report["status"] = "unavailable"
                report["reason"] = "final backend trace adapter not supplied"
            else:
                report.update(compare(args.cpu_trace, args.gpu_trace))
    except (ValueError, KeyError, OSError, TypeError, AttributeError, subprocess.TimeoutExpired) as e:
        report.update(status="fail", reason=str(e))
    (out / "report.json").write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
    (out / "report.md").write_text("# Renderer verification\n\nStatus: " + report["status"] +
                                  "\n\nSee report.json for conditions and results.\n", encoding="utf-8")
    return 0 if report["status"] == "pass" else 77 if report["status"] == "unavailable" else 1

if __name__ == "__main__":
    raise SystemExit(main())
