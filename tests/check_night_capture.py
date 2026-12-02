"""Validate authentic Night/Rain mission screenshots and broad frame coverage.

The capture comes from the game after indexed rendering and palette resolution.
Stock CPU/GPU captures must match exactly; the native 150% set must retain the
same drawable dimensions, populated edge strips, and (for rain3) a global flash
transition in the captured indexed world frames.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
import sys
from pathlib import Path

from PIL import Image


FRAME = re.compile(r"frame_(\d{6})\.idx$")


def files(directory: Path) -> dict[str, Path]:
    return {match.group(1): path for path in directory.glob("frame_*.idx")
            if (match := FRAME.fullmatch(path.name))}


def bmp_size(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:26]
    if len(data) < 26 or data[:2] != b"BM":
        raise ValueError(f"not a BMP: {path}")
    width, signed_height = struct.unpack_from("<ii", data, 18)
    height = abs(signed_height)
    if width <= 0 or height <= 0:
        raise ValueError(f"invalid BMP dimensions: {path}")
    return width, height


def edge_palette(path: Path, width: int, height: int) -> dict[str, int]:
    pixels = path.read_bytes()
    if len(pixels) != width * height:
        raise ValueError(f"indexed pixel count disagrees with BMP: {path}")
    strip_x = max(1, width // 20)
    strip_y = max(1, height // 20)
    regions = {
        "left": (pixels[y * width + x] for y in range(height) for x in range(strip_x)),
        "right": (pixels[y * width + x] for y in range(height) for x in range(width-strip_x, width)),
        "top": (pixels[y * width + x] for y in range(strip_y) for x in range(width)),
        "bottom": (pixels[y * width + x] for y in range(height-strip_y, height) for x in range(width)),
    }
    return {name: len(set(values)) for name, values in regions.items()}


def validate(mission: str, weather: str, cpu_dir: Path,
             gpu100_dir: Path, gpu150_dir: Path) -> dict:
    cpu = files(cpu_dir)
    gpu100 = files(gpu100_dir)
    gpu150 = files(gpu150_dir)
    if len(cpu) < 10 or set(cpu) != set(gpu100) or len(gpu150) < 10:
        raise ValueError(f"incomplete screenshots: cpu={len(cpu)} gpu100={len(gpu100)} gpu150={len(gpu150)}")
    pixel_parity = 0
    for frame, cpu_idx in cpu.items():
        gpu_idx = gpu100[frame]
        if hashlib.sha256(cpu_idx.read_bytes()).digest() != hashlib.sha256(gpu_idx.read_bytes()).digest():
            raise ValueError(f"CPU/native stock indexed frame mismatch at {frame}")
        bmp = cpu_idx.with_suffix(".bmp")
        gpu_bmp = gpu_idx.with_suffix(".bmp")
        if bmp_size(bmp) != bmp_size(gpu_bmp) or bmp_size(bmp) != bmp_size(cpu_idx.with_suffix(".bmp")):
            raise ValueError(f"CPU/native stock BMP size mismatch at {frame}")
        if hashlib.sha256(bmp.read_bytes()).digest() != hashlib.sha256(gpu_bmp.read_bytes()).digest():
            raise ValueError(f"CPU/native stock BMP mismatch at {frame}")
        Image.open(bmp).save(cpu_dir / f"frame_{frame}.png")
        Image.open(gpu_bmp).save(gpu100_dir / f"frame_{frame}.png")
        pixel_parity += 1
    coverage = {}
    dimensions = set()
    for frame, idx in gpu150.items():
        bmp = idx.with_suffix(".bmp")
        size = bmp_size(bmp)
        dimensions.add(size)
        edges = edge_palette(idx, *size)
        if min(edges.values()) < 4:
            raise ValueError(f"empty/flat expanded viewport edge at {frame}: {edges}")
        Image.open(bmp).save(gpu150_dir / f"frame_{frame}.png")
        coverage[frame] = edges
    if len(dimensions) != 1:
        raise ValueError(f"drawable size changed during capture: {sorted(dimensions)}")

    # Rain3 begins above the lightning threshold. A full-screen LUT transition
    # changes a large fraction of indexed world pixels between nearby samples.
    flash_fraction = 0.0
    flash_pair = None
    if weather == "rain3":
        samples = sorted(gpu150)
        for before, after in zip(samples, samples[1:]):
            if int(after) - int(before) > 60:
                continue
            first = (gpu150_dir / f"frame_{before}.idx").read_bytes()
            second = (gpu150_dir / f"frame_{after}.idx").read_bytes()
            if len(first) != len(second):
                continue
            changed = sum(a != b for a, b in zip(first, second)) / len(first)
            if changed > flash_fraction:
                flash_fraction = changed
                flash_pair = (before, after)
        if flash_fraction < 0.55:
            raise ValueError(f"no broad lightning transition found in Rain frames (max changed={flash_fraction:.3f})")

    return {
        "mission": mission,
        "weather": weather,
        "cpu_gpu_stock_frames_equal": pixel_parity,
        "native_zoom150_frames": len(gpu150),
        "drawable_size": next(iter(dimensions)),
        "expanded_world_edge_palette_counts": coverage,
        "lightning_max_adjacent_change_fraction": flash_fraction,
        "lightning_sample_pair": flash_pair,
    }


def main() -> None:
    if len(sys.argv) != 6:
        raise SystemExit("usage: check_night_capture.py mission weather cpu100 gpu100 gpu150")
    mission, weather = sys.argv[1:3]
    try:
        report = validate(mission, weather, *(Path(arg) for arg in sys.argv[3:]))
    except (OSError, ValueError) as exc:
        raise SystemExit(f"D07 visual capture failed: {exc}") from exc
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
