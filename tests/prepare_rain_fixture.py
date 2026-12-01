"""Prepare disposable gray1 mission data with rain3; never mutate golden data."""
from pathlib import Path
import argparse
import re
import shutil

MISSION = Path('gray/gray1m.tdf')
WEATHER = Path('!global/weather.tdf')


def prepare(source: Path, destination: Path) -> None:
    source = source.resolve()
    destination = destination.resolve()
    if not source.is_dir():
        raise ValueError(f'missing source data directory: {source}')
    if destination.exists() or destination.is_relative_to(source) or source.is_relative_to(destination):
        raise ValueError('destination must be new and separate from source data')
    mission_path = source / MISSION
    original = mission_path.read_bytes()
    weather_path = source / WEATHER
    weather = weather_path.read_bytes()
    pattern = rb'(?m)^([ \t]*weather[ \t]*=[ \t]*)smoke_below([ \t]*\r?$)'
    changed, count = re.subn(pattern, rb'\g<1>rain3\g<2>', original)
    assignments = re.findall(rb'(?mi)^[ \t]*weather[ \t]*=', original)
    if count != 1 or len(assignments) != 1:
        raise ValueError('expected exactly one gray1 smoke_below weather assignment')
    shutil.copytree(source, destination)
    (destination / MISSION).write_bytes(changed)
    if (destination / WEATHER).read_bytes() != weather:
        raise ValueError('global rain density, size, timing or color settings changed')
    if mission_path.read_bytes() != original:
        raise ValueError('source mission changed during fixture preparation')


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    try:
        prepare(args.source, args.destination)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'rain fixture preparation failed: {exc}\n')
    print(f'prepared disposable rain3 fixture at {args.destination}')


if __name__ == '__main__':
    main()
