"""Validate ordinary gameplay traces and captures for zoomed world markers."""
import argparse
import hashlib
import json
from pathlib import Path
import re

CASES = {
    'gpu-100': (100, 640, 400, 0, 320, 200),
    'gpu-125': (125, 800, 500, 0, 400, 250),
    'gpu-150': (150, 960, 600, 0, 480, 300),
    'gpu-wide-100': (100, 712, 400, 712, 356, 200),
    'gpu-wide-125': (125, 890, 500, 712, 445, 250),
    'gpu-wide-150': (150, 1068, 600, 712, 534, 300),
}
MARKER = re.compile(
    r'WORLD_MARKERTRACE radar=(\d+) aim=(\d+) view=(\d+)x(\d+) '
    r'expanded=(\d) mouse=(\d+),(\d+)'
)
INPUT = re.compile(r'INPUTVIEWTRACE zoom=(\d+) ')


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def validate_case(root, name, source_commit):
    zoom, view_width, view_height, widescreen, world_width, world_height = CASES[name]
    directory = root / name
    screenshot = directory / '05-aim.png'
    log_path = directory / 'run.log'
    meta_path = directory / 'capture.json'
    for path in (screenshot, log_path, meta_path):
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f'{name}: missing evidence file {path.name}')
    meta = json.loads(meta_path.read_text(encoding='utf-8'))
    if meta.get('source_commit') != source_commit or meta.get('backend') != 'gpu-gl' or meta.get('zoom') != zoom:
        raise ValueError(f'{name}: capture metadata does not match expected source/backend/zoom')
    if meta.get('replay_override') is not False:
        raise ValueError(f'{name}: marker was not captured during ordinary gameplay')
    args = meta.get('game_args')
    if not isinstance(args, list) or f'zoom={zoom}' not in args or f'widescreen={widescreen}' not in args:
        raise ValueError(f'{name}: launch arguments do not prove the expected zoom and viewport')
    if any(arg == '--demo' or arg.startswith('--demo=') or arg.startswith('gpu_zoom_replay_test=')
           for arg in args):
        raise ValueError(f'{name}: replay-only activation is present')
    if meta.get('aim_image_sha256') != sha256(screenshot):
        raise ValueError(f'{name}: aim screenshot hash mismatch')

    lines = log_path.read_text(encoding='utf-8', errors='replace').splitlines()
    markers = [(i, MARKER.search(line)) for i, line in enumerate(lines) if 'WORLD_MARKERTRACE ' in line]
    if not markers or not markers[-1][1]:
        raise ValueError(f'{name}: expected a valid live world marker trace')
    index, marker = markers[-1]
    radar, aim, width, height, expanded, mouse_x, mouse_y = map(int, marker.groups())
    if (radar, aim, width, height, expanded) != (1, 1, view_width, view_height, int(zoom > 100)):
        raise ValueError(f'{name}: marker is outside the expected world scope')
    if not (0 <= mouse_x < 320 and 0 <= mouse_y < 200):
        raise ValueError(f'{name}: marker input was outside the logical stock viewport')
    submitted = next((INPUT.search(line) for line in lines[index + 1:] if INPUT.search(line)), None)
    if submitted is None or int(submitted.group(1)) != zoom:
        raise ValueError(f'{name}: no matching zoom input submission followed the marker draw')
    if not any('strict indexed GPU scene active' in line for line in lines):
        raise ValueError(f'{name}: strict indexed GPU scene was not active')
    return {'zoom': zoom, 'world': [world_width, world_height], 'expanded': bool(expanded),
            'radar': bool(radar), 'aim': bool(aim), 'mouse': [mouse_x, mouse_y],
            'marker_trace': lines[index].strip(), 'screenshot': str(screenshot)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--source-commit', required=True)
    args = parser.parse_args()
    try:
        results = {name: validate_case(args.root, name, args.source_commit) for name in CASES}
        report = {'source_commit': args.source_commit, 'results': results}
        (args.root / 'aim-marker-summary.json').write_text(
            json.dumps(report, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        parser.exit(1, f'{exc}\n')
    print(json.dumps(report, indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
