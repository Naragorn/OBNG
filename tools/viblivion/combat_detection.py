"""Summarize complete detection probe intervals inside validated Gold Road windows."""

import argparse
import re
from collections import Counter, defaultdict
from pathlib import Path

import combat_report as report

FIELDS = [
    'calls',
    'misses',
    'nodes',
    'deepest',
    'same',
    'same_miss',
    'same_nodes',
    'older',
    'older_nodes',
    'changed',
    'changed_same',
    'wrong',
    'skipped',
]
PREDICTIONS = ['recent', 'recent_nodes', 'recent_wrong']


def read(lines):
    groups = {}
    columns = None
    for line in lines:
        if not line.startswith('DetectionLookup '):
            continue
        start, end, steps, pc, *counts = map(int, line.split()[1:])
        stop, frames, group = groups.setdefault(start, (end, steps, {}))
        if (stop, frames) != (end, steps):
            raise ValueError(f'conflicting interval at {start}')
        if columns is None:
            columns = FIELDS if len(counts) == len(FIELDS) else FIELDS + PREDICTIONS
        if pc in group or len(counts) != len(columns) or end <= start or steps <= 0:
            raise ValueError(f'bad probe row at {start}')
        row = dict(zip(columns, counts, strict=True))
        if row['wrong'] or row['skipped']:
            raise ValueError(f'walk mismatch or skipped calls at {start}')
        group[pc] = row
    if not groups:
        raise ValueError('no DetectionLookup intervals')
    return groups


def accumulate(total, values):
    for k, v in values.items():
        if k in ('deepest', 'skipped'):
            total[k] = max(total[k], v)
        else:
            total[k] += v


def window(groups, at):
    steps = 0
    result = defaultdict(Counter)
    previous = None
    for start, (end, frames, rows) in sorted(groups.items()):
        if start < at + 5000 or end > at + 15000:
            continue
        if (previous is not None and start != previous) or (previous is None and start > at + 6200):
            raise ValueError('incomplete interval coverage')
        previous = end
        steps += frames
        for pc, row in rows.items():
            accumulate(result[pc], row)
    if previous is None or previous < at + 13800:
        raise ValueError('missing final interval')
    return steps, result


def summarize(folder, mode):
    native = (folder / 'Harness.log').exists()
    if native:
        list(report.native_windows(folder, mode))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        starts = {n: (origin + t) * 1000 for n, t in report.native_starts(log, mode).items()}
        path = folder / 'stdout.log'
    else:
        list(report.classic_windows(folder, mode))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        starts = {int(n): int(t) / 10000 for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
        path = folder / 'plugin-logs/OBNG.log'
    with path.open(errors='replace') as stream:
        groups = read(stream)
    fields = next(row.keys() for _, _, rows in groups.values() for row in rows.values())
    print('wave steps return_pc', *fields)
    for count, at in starts.items():
        steps, rows = window(groups, at)
        overall = Counter()
        for pc, values in sorted(rows.items(), key=lambda row: -row[1]['nodes']):
            print(count, steps, hex(pc), *(values[key] for key in fields))
            accumulate(overall, values)
        print(count, steps, 'all', *(overall[key] for key in fields))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('mode', choices=['idle', 'default', 'stress'])
    args = parser.parse_args()
    summarize(args.folder, args.mode)
