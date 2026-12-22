"""Compare two packages over COMBAT_VR=1 runs of fifty-hold with the census: beats at OBVR's pose wait."""

import argparse
import csv
import re
from pathlib import Path
from statistics import mean

import beside
import combat_fifty as fifty
import package_ab

HZ = 90


def beats(waits):
    """(start, end, work ms, beats missed) from sorted (start, end) seconds of the pose waits.

    The wait returns on the headset's beat. The work is what lies between two waits, whatever the wait itself took.
    """
    return [
        (end0, end1, (start1 - end0) * 1000, max(0, round((end1 - end0) * HZ) - 1))
        for (_, end0), (start1, end1) in zip(waits, waits[1:], strict=False)
    ]


def summary(rows):
    work = sorted(r[2] for r in rows)
    time = sum(r[1] - r[0] for r in rows)
    return {
        'frames': len(rows), 'fps': len(rows) / time, 'work': mean(work), 'p95': work[int(0.95 * (len(work) - 1))],
        'p99': work[int(0.99 * (len(work) - 1))], 'worst': work[-1],
        'late': 100 * sum(r[3] > 0 for r in rows) / len(rows),
    }  # fmt: skip


def pose_waits(folder):
    """Sorted (start, end) seconds of the pose waits in the run's one capture."""
    (capture,) = [p for p in folder.glob('OBVR-performance-*') if not p.name.endswith('report')]
    with open(capture / 'cpu_events.csv', newline='') as file:
        return sorted(
            (int(r['start_tick']) / 1e7, int(r['end_tick']) / 1e7) for r in csv.DictReader(file) if r['event_type'] == 'poses_wait'
        )


def load(folder):
    text = (folder / 'summary.md').read_text()
    if ' - PASS' not in text or 'Single-pass stereo: OBNG took the eyes ok (0)' not in (folder / 'OBVR.log').read_text(errors='replace'):
        raise ValueError(f'{folder}: not a passed single-pass run')
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    waits = pose_waits(folder)
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    found = beside.bursts((folder / 'mangohud/beside.txt').read_text().splitlines())
    rows = beats(waits)
    out = {}
    for name, start, end in fifty.windows(marks):
        inside = [r for r in rows if start < r[0] and r[1] < end]
        if waits[0][0] > start:
            print(f'{folder.name}: the capture starts {waits[0][0] - start:.1f} s into {name}, window left out')
            continue
        if waits[-1][1] < end or len(inside) < 100:
            raise ValueError(f'{folder}: the capture does not cover {name}')
        calm = [r for r in inside if not beside.disturbed(found, r[0], r[1])]
        out[name] = inside, calm, package_ab.crowd(lines, start, end)
    if not out:
        raise ValueError(f'{folder}: the capture covers no window')
    return out


def show(folders):
    runs = [(package_ab.dll(f), f, load(f)) for f in folders]
    first = runs[0][0]
    pooled = {}
    names = [n for n in runs[0][2] if all(n in windows for _, _, windows in runs)]
    for name in names:
        print(f'\n{name}')
        for build, folder, windows in runs:
            inside, calm, (pc, total) = windows[name]
            side = 'A' if build == first else 'B'
            print(f'  {side} {folder.name[9:15]} fighting player {pc:.1f} all {total:.1f}, undisturbed {len(calm)} of {len(inside)}')
            for key in (name, 'all windows'):
                pooled.setdefault((key, side), []).extend(calm)
            if calm:
                print('    ' + ' '.join(f'{k}={v:.2f}' for k, v in summary(calm).items()))
    for name in (*names, 'all windows'):
        sides = [pooled.get((name, side)) for side in 'AB']
        if all(sides):
            a, b = map(summary, sides)
            print(f'{name:12s}', ', '.join(f'{k} {a[k]:.2f} -> {b[k]:.2f}' for k in a), f'({100 * (b["work"] / a["work"] - 1):+.1f}% work)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    show([f.resolve() for f in parser.parse_args().folders])
