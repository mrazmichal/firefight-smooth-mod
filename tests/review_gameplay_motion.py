"""Offline optical-flow diagnostic for gameplay recordings (requires cv2/numpy).

Dominant image translation is not ground truth for a sprite or a terrain layer.
Reports descriptive statistics only; does not establish sub-tick acceptance.
"""
import argparse
import json

import cv2
import numpy as np


def measure(previous, current):
    h, w = previous.shape
    mask = np.zeros_like(previous)
    mask[h * 9 // 100:h * 78 // 100, w * 2 // 100:w * 98 // 100] = 255
    points = cv2.goodFeaturesToTrack(previous, 250, .02, 8, mask=mask)
    if points is None:
        return None
    moved, status, _ = cv2.calcOpticalFlowPyrLK(previous, current, points, None)
    if moved is None or status is None:
        return None
    valid = status.ravel() == 1
    delta = (moved[valid] - points[valid]).reshape(-1, 2)
    if len(delta) < 10 or not np.isfinite(delta).all():
        return None
    median = np.median(delta, axis=0)
    return len(delta), float(np.median(np.linalg.norm(delta - median, axis=1))), float(np.linalg.norm(median))


def review(path):
    capture = cv2.VideoCapture(str(path))
    try:
        if not capture.isOpened():
            raise ValueError("cannot open recording")
        fps = float(capture.get(cv2.CAP_PROP_FPS))
        previous = None
        frames = 0
        rows = []
        while True:
            ok, frame = capture.read()
            if not ok:
                break
            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            if previous is not None:
                row = measure(previous, gray)
                if row is not None:
                    rows.append(row)
            previous = gray
            frames += 1
        if frames < 2 or not rows or not np.isfinite(fps) or fps <= 0:
            raise ValueError("insufficient recording or trackable features")
        data = np.asarray(rows)
        return dict(frames=frames, fps=fps, pairs=frames-1, tracked_pairs=len(rows),
                    min_tracks=int(data[:, 0].min()),
                    median_residual_px=float(np.median(data[:, 1])),
                    p95_pair_median_residual_px=float(np.percentile(data[:, 1], 95)),
                    max_dominant_translation_px=float(data[:, 2].max()))
    finally:
        capture.release()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video")
    args = parser.parse_args()
    try:
        print(json.dumps(review(args.video), indent=2, allow_nan=False))
    except (ValueError, cv2.error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
