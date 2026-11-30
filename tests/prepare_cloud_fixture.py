"""Prepare disposable cloud mission data; never replay an original golden on it."""
import argparse
from pathlib import Path
import re
import shutil

MISSION = Path('gray/gray1m.tdf')
WEATHER = Path('!global/weather.tdf')
ASSETS = (Path('flics/!global/cloud.flc'), Path('flics/!global/cloud_lo.flc'))


def prepare(source, destination):
    source, destination = Path(source).resolve(), Path(destination).resolve()
    if not source.is_dir():
        raise ValueError('Missing source data directory')
    if destination.exists() or destination.is_relative_to(source) or source.is_relative_to(destination):
        raise ValueError('Destination must be new and outside source data')
    for path in (MISSION, WEATHER, *ASSETS):
        if not (source / path).is_file():
            raise ValueError(f'Missing source file: {path}')
    # Byte operations preserve original encoding and line endings.
    mission = (source / MISSION).read_bytes()
    weather = (source / WEATHER).read_bytes()
    pattern = rb'(?m)^([ \t]*weather[ \t]*=[ \t]*)smoke_below([ \t]*\r?$)'
    changed, count = re.subn(pattern, rb'\g<1>clouds_test\g<2>', mission)
    if count != 1 or len(re.findall(rb'(?mi)^[ \t]*weather[ \t]*=', mission)) != 1:
        raise ValueError('Expected exactly one gray1 smoke_below assignment')
    if re.search(rb'(?mi)^[ \t]*area[ \t]+clouds_test\b', weather):
        raise ValueError('Cloud test area already exists')
    newline = b'\r\n' if b'\r\n' in weather else b'\n'
    area = newline.join((b'', b'', b' area clouds_test', b'  overscan=64',
                         b'  time=1', b'  max=24', b'  plane=8', b' endarea', b''))
    # Do not use hardlinks or symlinks: writes must not affect source data.
    shutil.copytree(source, destination)
    (destination / MISSION).write_bytes(changed)
    (destination / WEATHER).write_bytes(weather + area)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    try:
        prepare(args.source, args.destination)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'Cloud fixture preparation failed: {exc}\n')
    print(f'Cloud fixture prepared: {args.destination}; record a new replay before testing')


if __name__ == '__main__':
    main()
