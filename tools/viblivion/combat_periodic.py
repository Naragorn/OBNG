"""Validate the periodic team shadow run or compare adjacent balanced step groups."""

import argparse
import re
from pathlib import Path
from statistics import mean
from typing import NamedTuple

import combat_report as report


class Step(NamedTuple):
    mode: int
    start: int
    us: int
    calls: int
    built: int
    raw: int
    unique: int
    wrong: int
    team_us: int


def parse(lines):
    steps = []
    end = mode = None
    for line in lines:
        if not line.startswith('AllySteps '):
            continue
        _, m, first, stamp, *fields = line.split()
        time = int(stamp)
        if int(first) != len(steps) or not fields or (end is not None and (time != end or mode != int(m))):
            raise ValueError('incomplete or overlapping trace')
        mode = int(m)
        for field in fields:
            parts = list(map(int, field.split('/')))
            if len(parts) != 7 or min(parts) < 0 or mode not in (2, 3, 4):
                raise ValueError('invalid row')
            r = Step(mode, time, *parts)
            if r.wrong or r.unique > r.raw or r.built > r.calls:
                raise ValueError(f'failed check or bad counters at {time}')
            if mode != 2 and (len(steps) % 4 in (1, 2)) == (mode == 4) and r.built:
                raise ValueError('route ran in control step')
            steps.append(r)
            time += r.us
        end = time
    if not steps:
        raise ValueError('missing periodic ally probe')
    return steps


def whole_groups(steps, start, end):
    original, compact = [], []
    for i in range(0, len(steps) - 3, 4):
        a, b, c, d = steps[i : i + 4]
        if start <= a.start and d.start + d.us <= end:
            original.extend((a, d))
            compact.extend((b, c))
    if not original or steps[0].mode == 2:
        raise ValueError('no complete alternating group')
    return (compact, original) if steps[0].mode == 4 else (original, compact)


def pairs(steps, start, end):
    original, compact = whole_groups(steps, start, end)
    if sum(r.us for r in original + compact) < (end - start) * 0.9:
        raise ValueError('short window')
    return original, compact


def per_call(rows):
    calls = sum(r.calls for r in rows)
    if not calls or rows[0].mode == 2:
        return 'n/a'
    return f'{sum(r.team_us for r in rows) / calls:.2f}'


def describe(label, rows):
    times = sorted(r.us / 1000 for r in rows)
    print(
        label,
        f'steps={len(rows)} mean={mean(times):.4f} p99={times[int(0.99 * len(rows))]:.3f}',
        f'max={times[-1]:.3f} team={mean(r.team_us for r in rows) / 1000:.4f} usPerCall={per_call(rows)}',
        *(f'{key}={sum(getattr(r, key) for r in rows)}' for key in ('calls', 'built', 'raw', 'unique', 'wrong')),
    )


def workload(lines):
    return 'synthetic' if any(line.startswith('AllyOverlap synthetic ') for line in lines) else 'live'


def comparison(label, original, compact):
    describe(f'{label} original', original)
    describe(f'{label} compact', compact)
    deltas = [
        mean(a.us - b.us for a, b in zip(original[i : i + 2], compact[i : i + 2])) for i in range(0, len(original), 2)
    ]
    print(f'gain={mean(deltas) / 1000:.4f} ms, faster groups={sum(d > 0 for d in deltas)}/{len(deltas)}')


def late_sample(steps, start, end):
    original, compact = whole_groups(steps, start, end)
    seconds = sum(r.us for r in original + compact) / 1e6
    print(f'Exploratory late sample covers {seconds:.3f} s of {(end - start) / 1e6:.3f} s')
    comparison('late', original, compact)
    peak = max(compact, key=lambda r: r.raw)
    print(f'Peak compact input step raw={peak.raw} unique={peak.unique} calls={peak.calls}')


def summarize(folder, late=False):
    if (folder / 'OBVR.log').exists():
        list(report.classic_windows(folder, 'stress'))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        marks = {int(n): int(t) // 10 for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
        data = folder / 'plugin-logs/OBNG.log'
    else:
        list(report.native_windows(folder, 'stress'))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        marks = {n: round((t + origin) * 1e6) for n, t in report.native_starts(log, 'stress').items()}
        data = folder / 'stdout.log'
    lines = data.read_text(errors='replace').splitlines()
    print('workload', workload(lines))
    steps = parse(lines)
    if steps[0].mode == 2:
        describe('whole check log', steps)
        if not sum(r.built for r in steps):
            raise ValueError('no comparisons')
    for count, t in marks.items():
        start, stop = t + 5000000, t + 15000000
        if steps[0].mode == 2:
            window = [r for r in steps if start <= r.start and r.start + r.us <= stop]
            if sum(r.us for r in window) < 9000000:
                raise ValueError('short comparison window')
            describe(count, window)
        else:
            comparison(count, *pairs(steps, start, stop))
    if late:
        late_sample(steps, marks[150] + 21000000, marks[150] + 24000000)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--late', action='store_true', help='also sample complete groups 21–24 s after the last wave')
    args = parser.parse_args()
    summarize(args.folder, args.late)
