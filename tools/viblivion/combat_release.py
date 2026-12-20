"""Compare complete Classic packages at each Gold Road wave. Supply runs in execution order."""

import argparse
import hashlib
import re
from itertools import pairwise
from math import hypot, isfinite
from pathlib import Path
from statistics import mean
from zipfile import ZipFile

import combat
import combat_report as report

ROUTES = (
    'PeriodicAllies mode=1 at 00624323',
    'CombatEvents installed join=1 active=1',
    'CombatLookup installed mode=1',
    'CombatStop installed mode=1',
)


def check_routes(log, beta):
    lines = tuple(
        line.strip()
        for line in log.splitlines()
        if line.startswith(('PeriodicAllies ', 'CombatEvents ', 'CombatLookup ', 'CombatStop ', 'StopStep '))
    )
    if lines != (ROUTES if beta else ()):
        raise ValueError(f'wrong combat settings for this build: {lines[:6]}')


def check_order(flags, settings):
    order = ''.join('B' if beta else 'A' for beta in flags)
    if order not in ('AB', 'BA', 'ABBA', 'BAAB') or len(set(settings)) != 1 or len(flags) != len(settings):
        raise ValueError('need matched AB, BA, ABBA or BAAB runs')


def check_view(log):
    """The Gold Road third-person view is about 206 units behind the player."""
    expected = [f'{mark}{n}' for n in combat.COUNTS for mark in ('wave', 'check')]
    found = []
    for block in log.split('HandScript: mark ')[1:]:
        name = block.partition(' ')[0]
        if name not in expected:
            continue
        eye = re.search(
            r"^Camera: standing eye at the mark - not held, the engine's eye ([-.\d]+) ([-.\d]+) ", block, re.MULTILINE
        )
        if not eye or not 200 <= hypot(float(eye[1]), float(eye[2])) <= 210:
            raise ValueError(f'not the open third-person Gold Road view at {name}')
        found.append(name)
    if found != expected:
        raise ValueError('missing or duplicated camera checkpoint')


def combine(rows):
    if not rows:
        raise ValueError('empty window')
    count = sum(r[0] for r in rows)
    ms = sum(r[0] * r[1] for r in rows) / count
    return count, ms, 1000 / ms, max(r[4] for r in rows)


def covering_summary(frames, start, end, checkpoint):
    """Include every complete frame overlapping the window, even a stall across its end."""
    if not frames or not frames[0][0] <= start < end <= frames[-1][0]:
        raise ValueError('incomplete frame coverage')
    times = []
    for (prev, _, _), (t, ms, world) in pairwise(frames):
        if t <= start:
            continue
        if t >= checkpoint or not world or not isfinite(ms) or ms <= 0 or t <= prev:
            raise ValueError('invalid frame or overlap with debug text')
        # Both timestamps come from the same high-resolution MangoHud log.
        if abs((t - prev) * 1000 - ms) > 1:
            raise ValueError('frame duration does not explain the sample interval')
        times.append(ms)
        if t >= end:
            break
    times.sort()
    n = len(times)
    return (
        n,
        mean(times),
        times[int(0.95 * n)],
        times[int(0.99 * n)],
        times[-1],
        100 * sum(t > 1000 / 90 for t in times) / n,
    )


def exit_peak(frames, at):
    # This includes the console command and harness activity, not just AI work.
    if not frames or frames[0][0] > at or frames[-1][0] < at + 2:
        raise ValueError('incomplete exit window')
    times = []
    for (prev, _, _), (t, ms, world) in pairwise(frames):
        if t < at or prev >= at + 2:
            continue
        if not world or not isfinite(ms) or ms <= 0 or t <= prev or abs((t - prev) * 1000 - ms) > 50:
            raise ValueError('invalid exit frames')
        if t < at + 2:
            times.append(ms)
    return max(times)


def package(archive):
    with ZipFile(archive) as data:
        return tuple(hashlib.sha256(data.read('OBSE/Plugins/OBNG.' + ext)).hexdigest()[:16] for ext in ('dll', 'ini'))


def identity(folder, builds):
    summary = (folder / 'summary.md').read_text()
    if 'exclusive (asked for with --exclusive)' not in summary:
        raise ValueError('run was not exclusive')
    keys = ('- plugin setting:', '- load order:', '- game setting:', '- stand-in headset:')
    settings = tuple(line for line in summary.splitlines() if line.startswith(keys))
    runtime = re.search(r'OBVR\.dll ([a-f0-9]{16})', summary)
    if not runtime or not any(line.startswith('- game setting:') for line in settings):
        raise ValueError('missing runtime or game settings')
    digests = tuple(re.findall(r'plugin under test: .*/OBNG\.(?:dll|ini) \(([a-f0-9]{16})\)', summary))
    if len(set(builds)) != 2 or digests not in builds:
        raise ValueError('unrecognized build or INI')
    beta = digests == builds[1]
    check_routes((folder / 'plugin-logs/OBNG.log').read_text(errors='replace'), beta)
    return beta, (settings, runtime.group(1), (folder / 'script.txt').read_bytes())


def compare(mode, builds, folders, *, cover=False):
    if len({f.resolve() for f in folders}) != len(folders):
        raise ValueError('duplicate capture')
    flags, settings = zip(*(identity(f, builds) for f in folders))
    check_order(flags, settings)
    runs = {False: [], True: []}
    for beta, folder in zip(flags, folders):
        capture = report.classic_capture(folder, mode)
        check_view(capture[0])
        windows = report.classic_windows(folder, mode, capture=capture, covering=covering_summary if cover else None)
        data = {n: row for n, row, _ in windows}
        runs[beta].append(data)
        print(folder.name, 'B' if beta else 'A', 'mean / p99 / max in ms')
        for n, row in data.items():
            print(n, row[0], *(round(row[i], 3) for i in (1, 3, 4)))
        if mode == 'exits':
            print('exit window max ms', round(exit_peak(capture[1], capture[2]['sweep']), 3))
    for n in combat.COUNTS:
        a, b = [combine([run[n] for run in group]) for group in runs.values()]
        print(
            n,
            'frames / ms / fps / max ms',
            *[tuple(round(x, 3) for x in t) for t in (a, b)],
            'time saved %',
            round((1 - b[1] / a[1]) * 100, 2),
            'fps gain %',
            round((b[2] / a[2] - 1) * 100, 2),
        )


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('stress', 'guards', 'exits', 'default'))
    parser.add_argument('stable', type=Path)
    parser.add_argument('beta', type=Path)
    parser.add_argument('folders', type=Path, nargs='+')
    parser.add_argument('--cover', action='store_true', help='include complete frames crossing either time boundary')
    args = parser.parse_args()
    compare(args.mode, [package(args.stable), package(args.beta)], args.folders, cover=args.cover)
