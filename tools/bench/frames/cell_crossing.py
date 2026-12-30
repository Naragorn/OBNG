#!/usr/bin/env python3
"""Compare exterior cell transitions in the same validated terrain rides."""

import argparse
import csv
from pathlib import Path
import re
import statistics
import sys

import terrain_ride as ride

# Seconds after ride. Timed grid transitions on the two reference passes,
# 121023 and 121422. Never choose a different window per arm.
CENTRES = (4.2, 12.0, 19.8, 27.5, 35.35, 43.1, 50.9)
HALF = 0.35


def peaks(times, values):
    """Use every interval that overlaps each fixed band, including stalls."""
    if not values or len(times) != len(values)+1 or any(b <= a for a, b in zip(times, times[1:])):
        raise ValueError('incomplete or reversed interval series')
    if times[0] > CENTRES[0]-HALF or times[-1] < CENTRES[-1]+HALF:
        raise ValueError('missing a crossing')
    result = []
    for centre in CENTRES:
        result.append(max(v for a, b, v in zip(times[:-1], times[1:], values, strict=True)
                          if b > centre-HALF and a < centre+HALF))
    return result


def transitions(path, log, desktop, values):
    if desktop:
        hz, rows, marks, _ = ride.frames.read_run(path, True, '1280x800')
        start = marks['ride']
        ends = [r.end for r in rows if start+hz <= r.end <= start+55*hz]
    else:
        meta, cpu, _, _ = ride.stereo.read_capture(path)
        hz = meta['qpc_frequency']
        lo, hi = ride.stereo.bounds(meta, log, 'ride:finish', 1, 54)
        start = lo-hz
        ends = sorted(b for r in cpu if r['event_type'] == 'poses_wait'
                      and lo <= (b := ride.stereo.ticks(r)[1]) <= hi)
    return peaks([(tick-start)/hz for tick in ends], values)


def loads(log):
    """Parse total ticks of each outer grid call, independent of narrower scopes."""
    return [parse(line) for line in log.splitlines() if line.startswith('Scoped ')]


def parse(line):
    prefix, end, rate, dropped, *fields = line.split()
    if int(end) < 0 or prefix != 'Scoped' or int(rate) <= 0 or int(dropped):
        raise ValueError('invalid timer scale or lost data')
    costs = {}
    for pair in fields:
        name, raw = pair.split('=')
        count, ticks, scoped, inner, exclusive = map(int, raw.split('/'))
        if (name in costs or not 0 <= scoped <= count or not 0 <= exclusive <= inner <= ticks):
            raise ValueError('invalid timer counters')
        costs[name] = count, ticks/int(rate)
    return int(end), costs


def measured(log, start, hz):
    result = []
    for tick, cost in loads(log):
        t = (tick-start)/hz
        if not 1 <= t <= 55:
            continue
        i = len(result)
        if i >= len(CENTRES) or abs(CENTRES[i]-t) > HALF:
            raise ValueError('misaligned grid loads')
        incoming = 9 if i == 4 else 5
        for name, calls in (('grid:Load', 1), ('grid:LoadCell', 25), ('cell:Models', incoming),
                            ('slot:4D63A0', incoming), ('cell:Buffered', incoming), ('grid:Distant', 1)):
            if name not in cost or cost[name][0] != calls:
                raise ValueError('changed cell counts or buffer path')
        result.append((t, cost))
    if len(result) != len(CENTRES):
        raise ValueError('missing grid loads')
    return result


def preset(base, mode=2, *, arrays=False):
    key = 'PropertyArray' if arrays else 'AttachWorld'
    if (mode not in (1, 2) or base.count(b'[Route]\n') != 1 or
            any(name in base.lower() for name in (b'attachworld', b'propertyarray'))):
        raise ValueError('expected one Route section without experimental settings')
    return base.replace(b'[Route]\n', f'[Route]\n{key}={mode}\n'.encode())


def evidence(log, mode=2, *, arrays=False):
    route, other = ('PropertyArray', 'AttachWorld') if arrays else ('AttachWorld', 'PropertyArray')
    lines = [line for line in log.splitlines() if line.startswith(route+':')]
    if other + ':' in log or len(lines) < 2 or lines[0] != f'{route}: mode {mode}':
        raise ValueError('missing or wrong attachment mode')
    pattern = (r'PropertyArray: init (\d+) empty (\d+) fallback (\d+) mismatches (\d+)' if arrays else
               r'AttachWorld: cells (\d+) composed (\d+) collisions (\d+) fallback (\d+) other (\d+) mismatches (\d+)')
    previous = (0,) * (4 if arrays else 6)
    for line in lines[1:]:
        match = re.fullmatch(pattern, line)
        if not match:
            raise ValueError('invalid attachment counters')
        counts = tuple(map(int, match.groups()))
        if counts[-1] or any(b < a for a, b in zip(previous, counts, strict=True)):
            raise ValueError('mismatch or counter reset')
        if arrays and mode == 2 and (max(counts[:2]) > 1 or counts[2]):
            raise ValueError('unexpected per-object counters')
        previous = counts
    if not previous[0] or not previous[1]:
        raise ValueError('unused attachment route')
    return previous


def plugin(path):
    log = (path/'plugin-logs/OBNG.log').read_text(errors='replace')
    ride.counts(log)
    summaries = re.findall(r'^AttachBoundReuse: served (\d+), original \d+, mismatches (\d+)$', log, re.M)
    if not summaries or not int(summaries[-1][0]) or any(int(m) for _, m in summaries):
        raise ValueError('missing bound route or mismatches')
    return log


def frame_series(paths, base, writer, *, arrays=False):
    windows = []

    def observe(path, log, desktop, values):
        windows.append(transitions(path, log, desktop, values))

    rows, pooled = ride.check(paths, base, preset(base, arrays=arrays),
                              lambda log: evidence(log, arrays=arrays), observe=observe)
    fields = ['n', 'mean', 'p95', 'p99', 'worst']
    writer.writerow(['run', 'arm', 'dll', 'x', 'y', 'z', 'fps'] +
                    [kind+'_'+field for kind in ('frame', 'gpu') for field in fields] +
                    ['mean_peak', 'worst_peak', 'mean_diagonal', 'worst_diagonal'])
    crossings = {arm: [] for arm in pooled}
    for path, row, high in zip(paths, rows, windows, strict=True):
        arm = row[1]
        if arm != 'A':
            check = plugin(path)
            if arm == 'B' and ('AttachWorld:' in check or 'PropertyArray:' in check):
                raise ValueError('unexpected experimental route')
        crossings[arm].extend(high)
        writer.writerow(row + summary(high))
    for arm, (frame, gpu) in pooled.items():
        writer.writerow(['pooled', arm, '', '', '', '', f'{1000/statistics.fmean(frame):.3f}',
                         *ride.metrics(frame), *ride.metrics(gpu), *summary(crossings[arm])])


def summary(high):
    diagonal = high[4::len(CENTRES)]
    return [f'{v:.3f}' for values in (high, diagonal) for v in (statistics.fmean(values), max(values))]


def profile(path, base, mode, *, arrays=False):
    dll, ini, settings = ride.controls.read(path, True, None)
    if not dll or ini.overrides or ini.digest != ride.grass_trim.digest(preset(base, mode, arrays=arrays) if mode else base):
        raise ValueError('unexpected profile preset')
    script = 'obng-terrain-flat.txt' if 'Render.Enabled=0 ' in settings.mode else 'obng-terrain-vr.txt'
    expected = (Path(__file__).resolve().parents[2] / 'hand-scripts' / script).read_bytes()
    if (path/'script.txt').read_bytes() != expected.replace(b'GpuTiming=1', b'GpuTiming=0'):
        raise ValueError('unexpected profiling course')
    if settings.power != 15000000 or ride.inventory(path)['shaderpackage017.sdp'] != ride.grass_trim.STOCK:
        raise ValueError('unexpected power cap or shaders')
    obvr = (path/'OBVR.log').read_text(errors='replace')
    x = ride.course(obvr)[0]
    start, = [int(m[2]) for m in ride.controls.MARK.finditer(obvr) if m[1] == 'ride']
    log = plugin(path)
    n = 9 if arrays else 8
    if log.count(f'Timed: {n} of {n} functions timed at entry and return') != 1:
        raise ValueError('incomplete timer installation')
    if mode:
        evidence(log, mode, arrays=arrays)
    elif 'AttachWorld:' in log or 'PropertyArray:' in log:
        raise ValueError('unexpected attachment route')
    data = measured(log, start, 10_000_000)
    if arrays:
        counts = [row['property:Update'][0] for _, row in data]
        if counts != [16, 16, 16, 16, 28, 16, 16]:
            raise ValueError('changed number of property updates')
    return (settings, ini.index, ride.inventory(path)), dll, x, data


def compare(paths, base, writer, *, arrays=False):
    if len(paths) not in (2, 4) or len({p.name for p in paths}) != len(paths):
        raise ValueError('expected distinct B C or B C C B profiles')
    rows = [profile(p, base, mode, arrays=arrays) for p, mode in zip(paths, (0, 2, 2, 0))]
    if any(c != rows[0][0] for c, _, _, _ in rows):
        raise ValueError('changed profile controls')
    dlls = [dll for _, dll, _, _ in rows]
    if dlls[0] == dlls[1] or len(rows) == 4 and dlls != dlls[::-1]:
        raise ValueError('wrong build order')
    xs = [x for _, _, x, _ in rows]
    if max(xs)-min(xs) > 128:
        raise ValueError('divergent profile paths')
    scopes = ('grid:Load', 'grid:LoadCell', 'slot:4D63A0', 'cell:Models', 'cell:Buffered', 'grid:Distant')
    if arrays:
        scopes += ('property:Update',)
    writer.writerow(['run', 'arm', 'seconds', *scopes])
    for path, arm, (_, _, _, samples) in zip(paths, 'BCCB', rows):
        for t, costs in samples:
            writer.writerow([path.name, arm, f'{t:.3f}', *(f'{costs[k][1]:.4f}' for k in scopes)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', required=True, type=Path, help='previous OBNG preset for this series')
    parser.add_argument('--arrays', action='store_true', help='test PropertyArray instead of AttachWorld')
    parser.add_argument('--profile', action='store_true', help='timed CPU scopes from B C or B C C B')
    parser.add_argument('runs', nargs='+', type=Path, help='slot folders, default A B C or A B C C B A')
    args = parser.parse_args()
    action = compare if args.profile else frame_series
    action(args.runs, args.base.read_bytes(), csv.writer(sys.stdout, lineterminator='\n'), arrays=args.arrays)


if __name__ == '__main__':
    main()
