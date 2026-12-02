"""Exact byte image fixtures, with a controlled fractional translation oracle.

Raw captures: tightly packed top-down indexed (1 byte/pixel) or RGBA (4).
The synthetic fixture is not evidence of live gameplay motion.
"""
import argparse
import hashlib
import json
from pathlib import Path

def compare_bytes(a, b, width, height, channels):
    size = width * height * channels
    if min(width, height) < 1 or channels not in (1, 4) or len(a) != size or len(b) != size:
        raise ValueError("invalid dimensions or capture length")
    differences = [i // channels for i in range(0, size, channels)
                   if a[i:i+channels] != b[i:i+channels]]
    return {"different_pixels": len(differences),
            "first_difference": [differences[0] % width, differences[0] // width] if differences else None,
            "cpu_sha256": hashlib.sha256(a).hexdigest(), "gpu_sha256": hashlib.sha256(b).hexdigest()}

def fixture(width, height, x):
    # Four drawable pixels per source texel. Shift by one pixel at each quarter.
    image = bytearray(width * height)
    for y in range(2, 10):
        for px in range(x, x+8):
            image[y*width+px] = 37 if px-x < 4 else 91
    return bytes(image)

def motion(folder):
    width, height = 32, 16
    reports = []
    for name, direction in (("sprite", 1), ("camera", -1), ("stationary", 0)):
        for quarter in range(5):
            expected = fixture(width, height, 10 + direction * quarter)
            actual = (folder / f"{name}-{quarter}.idx").read_bytes()
            r = compare_bytes(expected, actual, width, height, 1)
            reports.append(dict(r, scenario=name, quarter=quarter))
    return reports

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["selftest", "compare", "motion", "generate"])
    p.add_argument("--cpu", type=Path)
    p.add_argument("--gpu", type=Path)
    p.add_argument("--width", type=int)
    p.add_argument("--height", type=int)
    p.add_argument("--channels", type=int, default=1)
    p.add_argument("--folder", type=Path)
    a = p.parse_args()
    if a.mode == "selftest":
        x, y = fixture(32, 16, 10), fixture(32, 16, 11)
        assert compare_bytes(x, x, 32, 16, 1)["different_pixels"] == 0
        assert compare_bytes(x, y, 32, 16, 1)["different_pixels"] == 24
        return 0
    if a.mode == "generate":
        a.folder.mkdir(parents=True)
        for name, direction in (("sprite", 1), ("camera", -1), ("stationary", 0)):
            for q in range(5):
                (a.folder / f"{name}-{q}.idx").write_bytes(fixture(32, 16, 10 + direction*q))
        return 0
    if a.mode == "motion":
        rows = motion(a.folder)
    else:
        rows = [compare_bytes(a.cpu.read_bytes(), a.gpu.read_bytes(), a.width, a.height, a.channels)]
    print(json.dumps(rows, indent=2))
    return int(any(r["different_pixels"] for r in rows))

if __name__ == "__main__":
    raise SystemExit(main())
