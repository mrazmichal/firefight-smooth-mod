"""Validate a wide/zoom weather capture and CPU/native trace parity."""
import argparse
from pathlib import Path
import re


SYNC = re.compile(r'^FF_SYNC tick=(\d+) rng=(\d+) checksum=(-?\d+)$')
STATE = re.compile(r'^STATETRACE (\d+) (\d+) (\d+)$')


def traces(log: Path):
    sync = []
    state = []
    for line in log.read_text(errors='replace').splitlines():
        m = SYNC.fullmatch(line)
        if m:
            sync.append(m.groups())
        m = STATE.fullmatch(line)
        if m:
            state.append(m.groups())
    if len(sync) < 100 or len(state) != len(sync):
        raise ValueError(f'{log}: incomplete simulation trace {len(sync)}/{len(state)}')
    for i, row in enumerate(sync, 1):
        if int(row[0]) != i:
            raise ValueError(f'{log}: discontinuous sync at {i}')
    for i, row in enumerate(state, 1):
        if int(row[0]) != i:
            raise ValueError(f'{log}: discontinuous state at {i}')
    if 'in sync to the end' not in log.read_text(errors='replace'):
        raise ValueError(f'{log}: replay did not finish in sync')
    return sync, state


def validate(root: Path, weather: str = 'rain3'):
    if weather not in ('rain3', 'snow2'):
        raise ValueError(f'unsupported weather effect: {weather}')
    weather_demo = (root / f'{weather}.rec').resolve()
    if not weather_demo.is_file() or weather_demo.stat().st_size < 1_000:
        raise ValueError(f'fresh {weather} demo was not recorded from the disposable mission')
    fixture_directory = 'rain-data' if weather == 'rain3' else 'snow-data'
    fixture_mission = root / fixture_directory / 'gray' / 'gray1m.tdf'
    if not fixture_mission.is_file() or not re.search(
            rf'(?m)^\s*weather\s*=\s*{weather}\s*$'.encode(), fixture_mission.read_bytes()):
        raise ValueError(f'{weather} mission override is missing from disposable data')
    backend_traces = {}
    for backend in ('cpu', 'native'):
        directory = root / backend
        log_path = directory / 'game.log'
        events = (directory / 'events.txt').read_text()
        video = directory / f'{weather}-wide-zoom150.mp4'
        if not video.is_file() or video.stat().st_size < 100_000:
            raise ValueError(f'{backend}: missing captured gameplay video')
        screenshots = [directory / f'{weather}-wide-zoom150-{second}s.png'
                       for second in (1, 3, 6)]
        if any(not image.is_file() or image.stat().st_size < 1_000 for image in screenshots):
            raise ValueError(f'{backend}: missing nonempty visual sample PNGs')
        for expected in (f'backend={backend}', f'weather={weather}', 'zoom=150', 'widescreen=1',
                         'video_frames=', 'video_rate=30/1'):
            if expected not in events:
                raise ValueError(f'{backend}: capture metadata lacks {expected}')
        log = log_path.read_text(errors='replace')
        if 'playing demo !' not in log or 'video: OpenGL ' not in log:
            raise ValueError(f'{backend}: not an actual OpenGL demo gameplay run')
        if f'{weather}.rec' not in log or f'demo={weather_demo}' not in events:
            raise ValueError(f'{backend}: not using the shared fresh {weather} reference')
        viewport = re.search(r'mods: widescreen (\d+)x400 \((\d+) columns each side\)', log)
        if not viewport or int(viewport.group(1)) <= 640 or int(viewport.group(2)) <= 0:
            raise ValueError(f'{backend}: widescreen did not expand beyond stock viewport')
        if backend == 'native':
            if 'experimental native indexed GPU scene active' not in log:
                raise ValueError('native backend was not activated')
            if re.search(r'using the SDL renderer|video: SDL renderer', log):
                raise ValueError('native backend silently fell back to SDL')
            transfer_reports = re.findall(r'GPU frame transfers:[^\r\n]*', log)
            expected_transfer = 'GPU frame transfers: legacy=0 seed=0 readback=0 uploaded=0 readpixels=0'
            if not transfer_reports or any(row != expected_transfer for row in transfer_reports):
                raise ValueError(f'unexpected or missing native transfer report: {transfer_reports}')
        sync, state = traces(log_path)
        start = re.search(r'capture_start_tick=(\d+)', events)
        end = re.search(r'capture_end_tick=(\d+)', events)
        if not start or not end or int(end.group(1))-int(start.group(1)) < 60:
            raise ValueError(f'{backend}: recording did not cover at least 60 advancing ticks')
        backend_traces[backend] = (sync, state)
    if backend_traces['cpu'] != backend_traces['native']:
        raise ValueError('CPU/native rain run changed authoritative sync/state traces')
    print(f'PASS: {weather} full gameplay, 150% wide viewport, CPU/native exact parity, '
          f'{len(backend_traces["cpu"][0])} synchronized ticks')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('evidence', type=Path)
    parser.add_argument('weather', nargs='?', choices=('rain3', 'snow2'), default='rain3')
    args = parser.parse_args()
    validate(args.evidence, args.weather)


if __name__ == '__main__':
    main()
