"""Run a backend-provided R10 adapter, with explicit capability negotiation.

Adapter CLI: adapter [fixed args] capabilities; adapter [fixed args] run
--backend cpu|gpu --conditions <json file> --trace <json file> --pref <dir>.
No game flags are guessed. A missing adapter never passes.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path
from renderer_verify import compare, stats, digest, TIMINGS, COUNTERS

def invoke(command, log):
    p = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=600)
    log.write_text(p.stdout + "\n" + p.stderr, encoding="utf-8")
    return p

def benchmark(adapter, conditions, out, repeat, *, allow_synthetic=False):
    if repeat < 3:
        raise ValueError("at least three repetitions")
    probe = invoke(adapter + ["capabilities"], out / "capabilities.log")
    if probe.returncode == 77:
        return {"status": "unavailable", "reason": "adapter reports unsupported"}
    if probe.returncode:
        raise ValueError("capability probe failed")
    caps = json.loads(probe.stdout)
    if not all(caps.get(k) is True for k in ("cpu", "gpu_gameplay", "strict_gpu", "trace_v1")):
        return {"status": "unavailable", "capabilities": caps}
    path = out / "conditions.json"
    path.write_text(json.dumps(conditions, indent=2), encoding="utf-8")
    results = []
    for i in range(repeat):
        traces = {}
        # Alternate order to reduce systematic thermal bias.
        for backend in (("cpu", "gpu") if i % 2 == 0 else ("gpu", "cpu")):
            folder = out / f"{i}-{backend}"
            folder.mkdir()
            trace = folder / "trace.json"
            p = invoke(adapter + ["run", "--backend", backend, "--conditions", str(path),
                                  "--trace", str(trace), "--pref", str(folder / "pref")],
                       folder / "run.log")
            if p.returncode:
                raise ValueError(f"{backend} run {i} exited {p.returncode}")
            data = json.loads(trace.read_text())
            if data["conditions"] != conditions:
                raise ValueError("adapter did not confirm requested conditions")
            traces[backend] = trace
        result = compare(traces["cpu"], traces["gpu"], allow_synthetic=allow_synthetic)
        result["trace_sha256"] = {k: digest(v) for k, v in traces.items()}
        result["hardware"] = json.loads(traces["gpu"].read_text())["hardware"]
        result["gpu_counters"] = {key: sum(f[key] for f in json.loads(traces["gpu"].read_text())["frames"]) for key in COUNTERS}
        results.append(result)
    if any(r["hardware"] != results[0]["hardware"] for r in results):
        raise ValueError("hardware changed between repetitions")
    aggregate = {b: {t: stats([r["timings"][b][t]["median"] for r in results])
                     if all(r["timings"][b][t] is not None for r in results) else None
                     for t in TIMINGS} for b in ("cpu", "gpu")}
    return {"status": "synthetic-pass" if all(r["status"] == "synthetic-pass" for r in results) else "pass" if all(r["status"] == "pass" for r in results) else "visual-validation-required",
            "conditions": conditions, "runs": results, "median_of_run_medians": aggregate}

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--adapter", nargs="+")
    p.add_argument("--conditions", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--repeat", type=int, default=3)
    a = p.parse_args()
    if a.repeat < 3:
        p.error("at least three repetitions")
    out = a.out.resolve()
    out.mkdir(parents=True)
    try:
        conditions = json.loads(a.conditions.read_text())
        result = benchmark(a.adapter, conditions, out, a.repeat) if a.adapter else {"status": "unavailable", "reason": "no adapter supplied"}
    except (OSError, ValueError, KeyError, TypeError, AttributeError, subprocess.TimeoutExpired) as e:
        result = {"status": "fail", "reason": str(e)}
    (out / "report.json").write_text(json.dumps(result, indent=2, allow_nan=False), encoding="utf-8")
    lines = ["# Renderer benchmark", "", "Status: " + result["status"], ""]
    for i, run in enumerate(result.get("runs", [])):
        lines += [f"## Repetition {i+1}", "", "| Backend | Phase | Median ms | p95 ms | p99 ms |", "|---|---|---:|---:|---:|"]
        for b, phases in run["timings"].items():
            for phase, s in phases.items():
                lines.append(f"| {b} | {phase} | " + (f"{s['median']:.3f} | {s['p95']:.3f} | {s['p99']:.3f} |" if s else "N/A | N/A | N/A |"))
    (out / "report.md").write_text("\n".join(lines)+"\n", encoding="utf-8")
    return {"pass": 0, "unavailable": 77}.get(result["status"], 1)

if __name__ == "__main__":
    sys.exit(main())
