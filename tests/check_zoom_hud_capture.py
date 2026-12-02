"""Validate ordinary CPU/GPU zoom gameplay screenshots and their provenance."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from check_hud_geometry import check, measure

CASES = {
    'cpu-100': ('cpu-gl', 100, (320, 200)),
    'gpu-100': ('gpu-gl', 100, (320, 200)),
    'gpu-125': ('gpu-gl', 125, (400, 250)),
    'gpu-150': ('gpu-gl', 150, (480, 300)),
    'gpu-wide-100': ('gpu-gl', 100, (356, 200)),
    'gpu-wide-125': ('gpu-gl', 125, (445, 250)),
    'gpu-wide-150': ('gpu-gl', 150, (534, 300)),
}
GAMEPLAY = re.compile(
    r'RESTARTTRACE gameplay-present \d+ backend=(cpu-gl|gpu-gl) '
    r'base=(\d+)x(\d+) world=(\d+)x(\d+)'
)
INPUT = re.compile(r'INPUTVIEWTRACE zoom=(\d+) ')


def sha256(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def validate_case(root, name, expected, source_commit):
    backend, zoom, world = expected
    widescreen = 712 if name.startswith('gpu-wide-') else 0
    directory = root / name
    image_path = directory / '00-gameplay.png'
    log_path = directory / 'run.log'
    meta_path = directory / 'capture.json'
    for path in (image_path, log_path, meta_path):
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f'{name}: missing evidence file {path.name}')
    meta = json.loads(meta_path.read_text(encoding='utf-8'))
    if (meta.get('backend'), meta.get('zoom'), meta.get('source_commit')) != (backend, zoom, source_commit):
        raise ValueError(f'{name}: capture metadata does not match expected backend, zoom, or source')
    if meta.get('replay_override') is not False:
        raise ValueError(f'{name}: capture is not marked as ordinary gameplay')
    args = meta.get('game_args')
    if not isinstance(args, list) or f'zoom={zoom}' not in args or any(
            arg == '--demo' or arg.startswith('--demo=') or
            arg.startswith('gpu_zoom_replay_test=') for arg in args):
        raise ValueError(f'{name}: launch arguments lack zoom provenance or use replay override')
    if f'widescreen={widescreen}' not in args:
        raise ValueError(f'{name}: launch arguments do not prove the expected widescreen mode')
    if meta.get('image_sha256') != sha256(image_path) or meta.get('log_sha256') != sha256(log_path):
        raise ValueError(f'{name}: evidence hash mismatch')

    lines = log_path.read_text(encoding='utf-8', errors='replace').splitlines()
    marker_index = next((i for i, line in enumerate(lines)
                         if (m := GAMEPLAY.search(line)) and m.group(1) == backend), None)
    if marker_index is None:
        raise ValueError(f'{name}: no authenticated gameplay submission for {backend}')
    marker = GAMEPLAY.search(lines[marker_index])
    observed_world = (int(marker.group(4)), int(marker.group(5)))
    expected_base = (356, 200) if widescreen else (320, 200)
    if observed_world != world or (int(marker.group(2)), int(marker.group(3))) != expected_base:
        raise ValueError(f'{name}: gameplay world extent mismatch: {observed_world}')
    input_index = next((i for i in range(marker_index - 1, -1, -1)
                        if INPUT.search(lines[i])), None)
    if input_index is None or int(INPUT.search(lines[input_index]).group(1)) != zoom:
        raise ValueError(f'{name}: preceding gameplay input trace does not prove zoom {zoom}')
    if any('GPU zoom replay active' in line or 'ZOOMTRACE expanded state guard passed' in line
           for line in lines):
        raise ValueError(f'{name}: replay-only zoom path was activated')
    if backend == 'gpu-gl' and not any('strict indexed GPU scene active' in line for line in lines):
        raise ValueError(f'{name}: strict indexed GPU scene was not active')

    metrics = measure(image_path)
    return {'backend': backend, 'zoom': zoom, 'world': list(observed_world),
            'input_trace': lines[input_index].strip(), 'gameplay_trace': lines[marker_index].strip(),
            'screenshot': str(image_path), 'metrics': metrics}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--source-commit', required=True)
    args = parser.parse_args()
    try:
        results = {name: validate_case(args.root, name, spec, args.source_commit)
                   for name, spec in CASES.items()}
        reference = results['cpu-100']['metrics']
        for name in CASES:
            if name == 'cpu-100':
                continue
            item = results[name]
            check(reference, item['metrics'], item['zoom'])
        report = {'source_commit': args.source_commit, 'replay_override': False,
                  'results': results}
        report_path = args.root / 'hud-geometry-summary.json'
        report_path.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        parser.exit(1, f'{exc}\n')
    print(json.dumps(report, indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
