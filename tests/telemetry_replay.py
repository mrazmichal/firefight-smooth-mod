"""Compare full native Level 1 replays with frame timing disabled/enabled."""
import argparse
import re
import subprocess
from pathlib import Path
from frame_trace import parse

PATTERNS = {
    "sync": r"FF_SYNC tick=(\d+) rng=\d+ checksum=-?\d+",
    "state": r"STATETRACE (\d+) \d+ \d+",
}

def validate(stdout, stderr, enabled):
    log = stdout + "\n" + stderr
    if ("in sync to the end" not in log
            or "experimental native indexed GPU scene active" not in log
            or re.search(r"using the SDL renderer|video: SDL renderer|execution failed", log)):
        raise ValueError("native replay did not complete successfully")
    traces = {}
    for kind, pattern in PATTERNS.items():
        matches = list(re.finditer(pattern, stdout))
        if len(matches) < 2 or any(int(m[1]) != i for i, m in enumerate(matches, 1)):
            raise ValueError("missing or discontinuous " + kind + " trace")
        traces[kind] = [m[0] for m in matches]
    if enabled:
        missions = parse(stdout)
        if sum(len(m) for m in missions) < 2:
            raise ValueError("insufficient frame timing records")
    elif re.search(r"\bFRAMETRACE\s", log):
        raise ValueError("disabled telemetry emitted records")
    return traces

def compare(exe, data, output, timeout=360):
    reference = None
    for enabled in (0, 1):
        directory = output / f"trace{enabled}"
        directory.mkdir(parents=True, exist_ok=False)
        command = [str(exe.resolve()), "--data", str(data.resolve()), "--pref",
                   str(directory.resolve()), "--fast", "--demo", "level1",
                   "gl=1", "gpu_native=1", "gpu_indexed=0", "fullscreen=0",
                   "scale=1", "smooth=1", "widescreen=0", "sos_none=1",
                   "replay_visual_clock=1", "replay_sync_trace=1",
                   "simulation_state_trace=1", "mission_render_every=1",
                   f"frame_trace={enabled}"]
        with (directory / "stdout.log").open("w") as out, (directory / "stderr.log").open("w") as err:
            subprocess.run(command, stdout=out, stderr=err, timeout=timeout, check=True)
        traces = validate((directory / "stdout.log").read_text(errors="replace"),
                          (directory / "stderr.log").read_text(errors="replace"), enabled)
        for kind, rows in traces.items():
            (directory / f"{kind}.trace").write_text("\n".join(rows) + "\n")
        if reference is None:
            reference = traces
        elif reference != traces:
            raise ValueError("telemetry changed synchronization or simulation state")
    print("Telemetry replay parity passed")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--exe", type=Path, required=True)
    p.add_argument("--data", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    compare(args.exe, args.data, args.output)
