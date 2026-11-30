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



def region_translation(previous, current, region):
    """Median displacement of features in a user-selected pixel rectangle."""
    x, y, w, h = region
    height, width = previous.shape
    if current.shape != previous.shape or min(x, y) < 0 or min(w, h) <= 0 or x+w > width or y+h > height:
        raise ValueError("invalid motion region")
    mask = np.zeros_like(previous)
    mask[y:y+h, x:x+w] = 255
    points = cv2.goodFeaturesToTrack(previous, 150, .02, 4, mask=mask)
    if points is None:
        return None
    moved, status, _ = cv2.calcOpticalFlowPyrLK(previous, current, points, None)
    if moved is None or status is None:
        return None
    back, reverse_status, _ = cv2.calcOpticalFlowPyrLK(current, previous, moved, None)
    if back is None or reverse_status is None:
        return None
    valid = (status.ravel() == 1) & (reverse_status.ravel() == 1)
    valid &= np.linalg.norm((back-points).reshape(-1, 2), axis=1) <= 1.0
    delta = (moved[valid]-points[valid]).reshape(-1, 2)
    if len(delta) < 4 or not np.isfinite(delta).all():
        return None
    return np.median(delta, axis=0), len(delta)


def relative_motion(previous, current, subject, reference):
    """Compare two disjoint ROIs; missing tracking never counts as zero motion."""
    x, y, w, h = subject
    a, b, c, d = reference
    if x < a+c and a < x+w and y < b+d and b < y+h:
        raise ValueError("motion regions overlap")
    first = region_translation(previous, current, subject)
    second = region_translation(previous, current, reference)
    if first is None or second is None:
        return None
    delta = first[0]-second[0]
    return dict(relative_dx=float(delta[0]), relative_dy=float(delta[1]),
                subject_tracks=first[1], reference_tracks=second[1])


def parse_region(value):
    try:
        region = tuple(map(int, value.split(",")))
        if len(region) != 4 or min(region[:2]) < 0 or min(region[2:]) <= 0:
            raise ValueError
        return region
    except ValueError:
        raise argparse.ArgumentTypeError("expected x,y,width,height in pixels")


def review_regions(path, subject, reference, start, pairs):
    """Short manually identified interval; fixed ROIs do not identify objects."""
    if start < 0 or pairs <= 0:
        raise ValueError("invalid frame interval")
    capture = cv2.VideoCapture(str(path))
    try:
        if not capture.isOpened():
            raise ValueError("cannot open recording")
        # Sequential decoding avoids keyframe seeking ambiguities.
        previous = None
        rows = []
        for i in range(start+pairs+1):
            ok, frame = capture.read()
            if not ok:
                raise ValueError("recording ends before requested interval")
            if i < start:
                continue
            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            if previous is not None:
                row = relative_motion(previous, gray, subject, reference)
                if row is not None:
                    rows.append(dict(frame=i, **row))
            previous = gray
        if not rows:
            raise ValueError("no pairs with both regions trackable")
        return dict(start_frame=start, requested_pairs=pairs, tracked_pairs=len(rows),
                    samples=rows)
    finally:
        capture.release()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video")
    parser.add_argument("--subject", type=parse_region)
    parser.add_argument("--reference", type=parse_region)
    parser.add_argument("--start", type=int, default=0)
    parser.add_argument("--pairs", type=int, default=1)
    args = parser.parse_args()
    if (args.subject is None) != (args.reference is None):
        parser.error("both --subject and --reference are required")
    try:
        result = (review_regions(args.video, args.subject, args.reference, args.start, args.pairs)
                  if args.subject is not None else review(args.video))
        print(json.dumps(result, indent=2, allow_nan=False))
    except (ValueError, cv2.error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
