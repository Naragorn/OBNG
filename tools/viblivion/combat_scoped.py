"""Split main-thread combat work inside and outside RunDetection."""

import argparse
import re
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean
from typing import NamedTuple

import combat_report as report


class Cost(NamedTuple):
    calls: int = 0
    ms: float = 0
    inside: int = 0
    within: float = 0
    own: float = 0


class Step(NamedTuple):
    end: int
    stats: dict[str, Cost]


def parse(lines, scope='detect'):
    steps = []
    for line in lines:
        if not line.startswith('Scoped '):
            continue
        _, end, rate, bad, *fields = line.split()
        end, rate = int(end), int(rate)
        if bad != '0' or rate <= 0 or (steps and steps[-1].end >= end):
            raise ValueError(f'invalid scoped sample at {end}')
        data = defaultdict(Cost)
        own_sum = subtree = duration = 0
        for field in fields:
            name, values = field.split('=')
            calls, total, inside, elapsed, own = map(int, values.split('/'))
            if name in data or not (0 <= inside <= calls and 0 <= own <= elapsed <= total):
                raise ValueError(f'bad counters in {name} at {end}')
            if (inside == 0 and elapsed) or (calls == inside and total != elapsed):
                raise ValueError(f'bad scope in {name} at {end}')
            data[name] = Cost(calls, total / rate, inside, elapsed / rate, own / rate)
            own_sum += own
            if name == scope:
                subtree = elapsed
            if (name == scope or scope == 'step') and inside != calls:
                raise ValueError('incomplete scope')
            if name == 'step':
                duration = total
        if (
            data['step'].calls != 1
            or data['step'].inside != int(scope == 'step')
            or own_sum != subtree
            or not 0 <= subtree <= duration
        ):
            raise ValueError(f'step or {scope} partition mismatch at {end}')
        steps.append(Step(end, data))
    if not steps:
        raise ValueError('no scoped trace')
    return steps


def window(steps, start, stop):
    selected = [s for s in steps if start <= s.end < stop]
    covered = sum(s.stats['step'].ms for s in selected)
    if not selected or abs(covered - (stop - start) / 10000) > 250:
        raise ValueError(f'incomplete window ({covered:.2f} ms)')
    return selected


def peak(steps):
    return max(steps, key=lambda s: s.stats['detect'].within)


def describe(label, steps):
    total = Counter()
    for step in steps:
        for name, cost in step.stats.items():
            for key, value in zip(Cost._fields, cost):
                total[name, key] += value
    n = len(steps)
    print(
        label,
        f'{n} steps, mean {mean(s.stats["step"].ms for s in steps):.3f},',
        f'max {max(s.stats["step"].ms for s in steps):.3f} ms',
    )
    print('name            ms/step    calls   in detect   own ms   inside calls')
    for name in sorted({k for k, _ in total}, key=lambda k: -total[k, 'ms']):
        print(
            f'{name:12s} {total[name, "ms"] / n:10.4f} {total[name, "calls"]:8} {total[name, "within"] / n:10.4f}',
            f'{total[name, "own"] / n:9.4f} {total[name, "inside"]:9}',
        )


class Trial(NamedTuple):
    duplicates: int
    insertions: int
    skips: int
    forward: int
    reverse: int
    active: int
    nodes: int
    short: int
    wrong: int


def trial_rows(lines):
    rows = []
    for line in lines:
        if not line.startswith('EventTrial ') or line == 'EventTrial installed':
            continue
        tick, *values = map(int, line.split()[1:])
        if len(values) != len(Trial._fields) or min(values) < 0 or (rows and tick <= rows[-1][0]):
            raise ValueError(f'bad trial sample at {tick}')
        c = Trial(*values)
        if c.wrong or c.reverse > c.forward or not 2 * c.active <= c.short <= c.nodes:
            raise ValueError(f'event trial mismatch at {tick}')
        if (
            (c.nodes and not c.active)
            or (c.forward and not (c.duplicates or c.insertions))
            or (c.reverse and not c.insertions)
        ):
            raise ValueError(f'unattributed event trial work at {tick}')
        rows.append((tick, c))
    if not rows:
        raise ValueError('missing trial')
    return rows


def trial_totals(label, rows):
    if not rows:
        print(label, 'no visits')
        return
    totals = Trial(*(sum(c[i] for _, c in rows) for i in range(len(Trial._fields))))
    print(label, totals)


def check_classic(lines, trial):
    if trial:
        if 'EventTrial installed' not in lines:
            raise ValueError('missing event trial')
    elif 'Timed: Scoped totals and exclusive ticks within detect' not in lines or not any(
        line.startswith('Timed: 21 of 21 functions timed at entry and return') for line in lines
    ):
        raise ValueError('missing Classic combat timers')


def summarize(folder, late=False, trial=False):
    classic = (folder / 'OBVR.log').exists()
    if classic:
        list(report.classic_windows(folder, 'stress'))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        marks = {int(n): int(t) for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
        data = folder / 'plugin-logs/OBNG.log'
    else:
        list(report.native_windows(folder, 'stress'))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        marks = {n: round((t + origin) * 1e7) for n, t in report.native_starts(log, 'stress').items()}
        data = folder / 'stdout.log'
    lines = data.read_text(errors='replace').splitlines()
    if classic:
        check_classic(lines, trial)
    if trial:
        samples = trial_rows(lines)
        if not any(c.insertions or c.duplicates for _, c in samples):
            raise ValueError('no join comparisons')
        trial_totals('whole log', samples)
    else:
        steps = parse(lines)
    windows = [(str(n), t, 5, 15) for n, t in marks.items()]
    if late:
        windows.append(('late', marks[150], 21, 24))
    for label, t, lo, hi in windows:
        if trial:
            trial_totals(label, [(end, c) for end, c in samples if t + lo * 10000000 <= end < t + hi * 10000000])
            continue
        rows = window(steps, t + lo * 10000000, t + hi * 10000000)
        describe(label, rows)
        worst = peak(rows)
        describe(f'{label} peak detection +{(worst.end - t) / 1e7:.4f}s', [worst])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--late', action='store_true')
    parser.add_argument('--trial', action='store_true', help='report event counts instead of timings')
    args = parser.parse_args()
    summarize(args.folder, args.late, args.trial)
