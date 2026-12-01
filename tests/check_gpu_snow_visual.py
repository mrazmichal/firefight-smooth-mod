#!/usr/bin/env python3
"""Validate authentic snow2 mission framebuffer captures without image deps."""
from __future__ import annotations

import json
import re
import struct
import sys
from pathlib import Path

SNOW_RGB = (35, 34, 42)


def bmp_pixels(path: Path):
    raw = path.read_bytes()
    if len(raw) < 54 or raw[:2] != b"BM":
        raise ValueError(f"not a BMP framebuffer: {path}")
    offset = struct.unpack_from("<I", raw, 10)[0]
    dib_size = struct.unpack_from("<I", raw, 14)[0]
    width = struct.unpack_from("<i", raw, 18)[0]
    signed_height = struct.unpack_from("<i", raw, 22)[0]
    planes, bpp = struct.unpack_from("<HH", raw, 26)
    compression = struct.unpack_from("<I", raw, 30)[0]
    if width <= 0 or signed_height == 0 or planes != 1 or bpp not in (8, 24, 32) or compression != 0:
        raise ValueError(f"unsupported BMP layout in {path}: {width}x{signed_height}, bpp={bpp}")
    height = abs(signed_height)
    stride = ((width * bpp + 31) // 32) * 4
    if offset + stride * height > len(raw):
        raise ValueError(f"truncated BMP framebuffer: {path}")
    palette = []
    if bpp == 8:
        used = struct.unpack_from("<I", raw, 46)[0]
        palette_count = used or 256
        palette_start = 14 + dib_size
        if palette_start + palette_count * 4 > offset:
            raise ValueError(f"invalid BMP palette: {path}")
        for i in range(palette_count):
            b, g, r, _ = raw[palette_start + i * 4 : palette_start + i * 4 + 4]
            palette.append((r, g, b))
        target_index = min(
            range(len(palette)),
            key=lambda i: sum((palette[i][c] - SNOW_RGB[c]) ** 2 for c in range(3)),
        )
        target_rgb = palette[target_index]
    else:
        target_index = None
        target_rgb = SNOW_RGB

    def rows():
        for y in range(height):
            stored_y = height - 1 - y if signed_height > 0 else y
            row = memoryview(raw)[offset + stored_y * stride : offset + (stored_y + 1) * stride]
            pixels = []
            if bpp == 8:
                for x in range(width):
                    idx = row[x]
                    pixels.append(palette[idx])
            else:
                channels = bpp // 8
                for x in range(width):
                    b, g, r = row[x * channels : x * channels + 3]
                    pixels.append((r, g, b))
            yield pixels

    return width, height, bpp, target_index, target_rgb, rows()


def measure(path: Path):
    width, height, bpp, target_index, target_rgb, rows = bmp_pixels(path)
    counts = {"all": 0, "left": 0, "right": 0, "top": 0, "bottom": 0}
    threshold = 18 * 18
    for y, row in enumerate(rows):
        for x, rgb in enumerate(row):
            distance = sum((rgb[c] - SNOW_RGB[c]) ** 2 for c in range(3))
            if distance <= threshold:
                counts["all"] += 1
                if x < width // 10:
                    counts["left"] += 1
                if x >= width * 9 // 10:
                    counts["right"] += 1
                if y < height // 10:
                    counts["top"] += 1
                if y >= height * 9 // 10:
                    counts["bottom"] += 1
    return {
        "file": path.name,
        "width": width,
        "height": height,
        "bpp": bpp,
        "snow_palette_index": target_index,
        "snow_palette_rgb": target_rgb,
        "snow_tone_pixels": counts,
    }


def main(root: Path):
    report = {"mission": "white1", "weather": "snow2", "configs": {}}
    reference_indices = None
    for case in ("cpu100", "gpu100", "gpu150"):
        directory = root / case
        indices = sorted(p.name for p in directory.glob("frame_*.idx"))
        bitmaps = sorted(directory.glob("frame_*.bmp"))
        if len(indices) < 10 or len(indices) != len(bitmaps):
            raise ValueError(f"{case}: expected matching indexed and BMP captures, got {len(indices)}/{len(bitmaps)}")
        if reference_indices is None:
            reference_indices = indices
        elif indices != reference_indices:
            raise ValueError(f"{case}: capture tick set differs from CPU reference")
        frames = []
        trace_rows = {}
        trace_text = (directory / "stdout.log").read_text(errors="replace") + "\n" + (directory / "stderr.log").read_text(errors="replace")
        for match in re.finditer(r"FRAMETRACE (\d+) (\d+) \d+", trace_text):
            trace_rows[int(match.group(1))] = int(match.group(2))
        if not trace_rows:
            raise ValueError(f"{case}: no frame-to-tick FRAMETRACE rows")
        for name in indices:
            match = re.search(r"frame_(\d+)\.idx$", name)
            if not match:
                raise ValueError(f"unexpected capture index name: {name}")
            frame = int(match.group(1))
            if frame % 47:
                raise ValueError(f"capture frame interval is not 47: {name}")
            nearby = [seq for seq in range(frame - 2, frame + 3) if seq in trace_rows]
            if not nearby:
                raise ValueError(f"{case}: no frame-trace row near captured frame {frame}")
            seq = min(nearby, key=lambda value: abs(value - frame))
            frames.append({"capture_frame": frame, "trace_seq": seq, "tick": trace_rows[seq]})
        offsets = {entry["trace_seq"] - entry["capture_frame"] for entry in frames}
        if len(offsets) != 1:
            raise ValueError(f"{case}: capture frame does not map consistently to FRAMETRACE: {offsets}")
        ticks = [entry["tick"] for entry in frames]
        lifecycle_phases = {tick % 60 for tick in ticks}
        if len(lifecycle_phases) < 50:
            raise ValueError(f"{case}: captures do not cover the 60-step Snow particle cycle ({len(lifecycle_phases)}/60 phases)")
        measures = [measure(path) for path in bitmaps]
        sizes = {(m["width"], m["height"], m["bpp"]) for m in measures}
        if len(sizes) != 1:
            raise ValueError(f"{case}: inconsistent framebuffer geometry: {sizes}")
        total_snow_tone = sum(m["snow_tone_pixels"]["all"] for m in measures)
        if total_snow_tone == 0:
            raise ValueError(f"{case}: no pixels near snow2 weather color {SNOW_RGB}")
        report["configs"][case] = {
            "capture_count": len(measures),
            "capture_frames": frames,
            "capture_frame_trace_offset": next(iter(offsets)),
            "particle_cycle_phases": len(lifecycle_phases),
            "framebuffer": {k: measures[0][k] for k in ("width", "height", "bpp")},
            "snow_palette_index": measures[0]["snow_palette_index"],
            "snow_palette_rgb": measures[0]["snow_palette_rgb"],
            "snow_tone_pixels_total": total_snow_tone,
            "snow_tone_pixels_min": min(m["snow_tone_pixels"]["all"] for m in measures),
            "snow_tone_pixels_max": max(m["snow_tone_pixels"]["all"] for m in measures),
            "edge_tone_pixels_total": {
                side: sum(m["snow_tone_pixels"][side] for m in measures)
                for side in ("left", "right", "top", "bottom")
            },
        }
    # Zoom=150 should draw weather through the expanded visual world, including
    # every drawable edge. The independent geometry fixture separately checks
    # the exact repeated-particle oracle.
    edges = report["configs"]["gpu150"]["edge_tone_pixels_total"]
    missing = [side for side, count in edges.items() if not count]
    if missing:
        raise ValueError(f"gpu150 has no snow-colored pixels at expanded edges: {missing}")
    print(json.dumps(report, indent=2, sort_keys=True))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: check_gpu_snow_visual.py PREF")
    try:
        main(Path(sys.argv[1]))
    except (OSError, ValueError, struct.error) as error:
        print(f"snow framebuffer validation failed: {error}", file=sys.stderr)
        raise SystemExit(1)
