"""Validate per-event comparisons and report whole, balanced groups of combat steps."""

import argparse
import re
from pathlib import Path
from statistics import mean
from typing import NamedTuple

import combat_report as report


class Step(NamedTuple):
    mode: int
    serial: int
    end: int
    fast: int
    queries: int
    events: int
    hits: int
    misses: int
    wrong: int
    ns: int
    us: int


def parse(lines, *, diagnostics=False):
    steps = []
    for line in lines:
        if not line.startswith('EventLookup '):
            continue
        row = list(map(int, line.split()[1:]))
        if len(row) != 10 or min(row) < 0:
            raise ValueError('bad lookup row')
        r = Step(*row, row[2] - steps[-1].end if steps else 0)
        if r.serial != len(steps) or (steps and (r.mode != steps[-1].mode or r.us <= 0)):
            raise ValueError('missing or unordered steps')
        expected = r.mode in (5, 6) or (r.mode in (3, 4, 7, 8) and ((r.serial % 4 in (1, 2)) != (r.mode in (4, 8))))
        modes = (5, 6, 7, 8) if diagnostics else (2, 3, 4)
        if r.mode not in modes or r.fast != int(expected) or r.wrong or r.hits + r.misses > r.events:
            raise ValueError(f'lookup mismatch or invalid counters at {r.end}')
        if not expected and r.mode in (3, 4) and r.hits + r.misses:
            raise ValueError('control used fast path')
        steps.append(r)
    if not steps or (not diagnostics and not sum(s.hits + s.misses for s in steps)):
        raise ValueError('no optimized visits')
    return steps


def groups(steps, start, end):
    arms = ([], [])
    # Discard the first group because step zero has no prior timestamp.
    for i in range(4, len(steps) - 3, 4):
        rows = steps[i : i + 4]
        if rows[0].end - rows[0].us >= start and rows[-1].end <= end:
            for r in rows:
                arms[r.fast].append(r)
    return arms


def paired_groups(control, fast):
    """Compare mean time per query within each complete group of four steps."""
    lower = eligible = 0
    for i in range(0, len(control), 2):
        a, b = control[i : i + 2], fast[i : i + 2]
        qa, qb = sum(s.queries for s in a), sum(s.queries for s in b)
        if qa and qb:
            eligible += 1
            lower += sum(s.ns for s in b) * qa < sum(s.ns for s in a) * qb
    return lower, eligible


def compare(steps, start, end):
    arms = groups(steps, start, end)
    if not all(arms):
        raise ValueError('no complete groups')
    print(f'coverage {sum(r.us for arm in arms for r in arm) / (end - start):.3f}')
    lower, eligible = paired_groups(*arms)
    print(f'lower cost per query in {lower} of {eligible} groups with work in both arms')
    for rows in arms:
        totals = {k: sum(getattr(s, k) for s in rows) for k in ('queries', 'events', 'hits', 'misses', 'ns')}
        per = totals['ns'] / totals['queries'] / 1e3 if totals['queries'] else None
        print(
            'fast',
            rows[0].fast,
            'steps',
            len(rows),
            'mean/worst ms',
            round(mean(s.us for s in rows) / 1e3, 4),
            max(s.us for s in rows) / 1e3,
            'lookup mean/worst ms',
            round(mean(s.ns for s in rows) / 1e6, 5),
            max(s.ns for s in rows) / 1e6,
            'us/query',
            per,
            totals,
        )


def summarize(folder):
    if (folder / 'OBVR.log').exists():
        list(report.classic_windows(folder, 'stress'))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        start = int(re.search(r'HandScript: mark wave150 .*?tick (\d+)\)', log).group(1)) // 10
        data = folder / 'plugin-logs/OBNG.log'
    else:
        list(report.native_windows(folder, 'stress'))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        start = round((report.native_starts(log, 'stress')[150] + origin) * 1e6)
        data = folder / 'stdout.log'
    steps = parse(data.read_text(errors='replace').splitlines())
    print(
        'whole',
        steps[0].mode,
        len(steps),
        {k: sum(getattr(s, k) for s in steps) for k in ('queries', 'events', 'hits', 'misses', 'wrong')},
    )
    if steps[0].mode != 2:
        for lo, hi in [(5, 15), (21, 24)]:
            print('wave 150', lo, hi)
            compare(steps, start + lo * 1000000, start + hi * 1000000)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
