"""Validate weather command-emission evidence, not framebuffer coverage."""
import argparse
import collections
import json
import re
from pathlib import Path

LAYERS = ("fog", "cloud", "background-scope")
PAIR = r"(-?\d+),(-?\d+)"
ROW = re.compile(
    r"WEATHERTRACE layer=(fog|cloud|background-scope) native=([01]) viewport="
    + PAIR + r" offset=" + PAIR + r" item=(\d+) phase=(\d+) anchor="
    + PAIR + r" fine=" + PAIR + r" exact16=" + PAIR + r" period=" + PAIR + r"\s*$"
)


def validate(lines, required=("fog", "cloud", "background-scope"),
             native=True, expanded=False):
    """Require each requested layer in the requested scope.

    Rows have no frame identity: do not infer temporal continuity, unique
    particles, complete coverage, or successful GPU submission from them.
    """
    counts = collections.Counter()
    total = 0
    for lineno, line in enumerate(lines, 1):
        if "WEATHERTRACE " not in line:
            continue
        match = ROW.fullmatch(line[line.index("WEATHERTRACE "):])
        if not match:
            raise ValueError(f"line {lineno}: malformed WEATHERTRACE")
        layer, *values = match.groups()
        mode, w, h, ox, oy, item, phase, x, y, fx, fy, dx, dy, px, py = map(int, values)
        if w <= 0 or h <= 0:
            raise ValueError(f"line {lineno}: invalid viewport")
        if not mode and (dx or dy):
            raise ValueError(f"line {lineno}: legacy scope has exact residual")
        if layer == "background-scope":
            if px or py or item or phase:
                raise ValueError(f"line {lineno}: invalid background scope metadata")
        elif px <= 0 or py <= 0:
            raise ValueError(f"line {lineno}: invalid weather period")
        total += 1
        if mode == int(native) and (not expanded or ox or oy):
            counts[layer] += 1
    missing = set(required) - counts.keys()
    if missing:
        raise ValueError("missing required scope/layers: " + ", ".join(sorted(missing)))
    return {"rows": total, "matching_layers": dict(counts),
            "native": native, "expanded_required": expanded}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--require", nargs="+", choices=LAYERS, default=list(LAYERS))
    parser.add_argument("--legacy", action="store_true")
    parser.add_argument("--expanded", action="store_true")
    args = parser.parse_args()
    try:
        with args.log.open() as stream:
            report = validate(stream, args.require, not args.legacy, args.expanded)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"Weather trace validation failed: {exc}\n")
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
