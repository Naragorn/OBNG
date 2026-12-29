#!/usr/bin/env python3
"""Read OBNG PathQueue summaries in complete windows between desktop marks."""

import argparse
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import re

import frames

PREFIX = 'PathQueue: '
TIMERS = ('request', 'check', 'remove', 'update', 'inline', 'toSuccess', 'toFailure')
GROUPS = (
    'requests immediate ignored repeatWaiting repeatSuccess repeatFailure changed',
    'pending success failure cancelled unmatched lost',
    'samples sumHigh sumRegular maxDepth inFlight idleWithQueue',
)


@dataclass
class Window:
    start: int
    end: int
    counts: dict
    times: dict
    worker: tuple


def reading(it):
    try:
        return next(it)
    except StopIteration:
        raise ValueError('incomplete path summary') from None


def parse(lines, rate):
    rows = (line[len(PREFIX):] for line in lines if line.startswith(PREFIX))
    if reading(rows) != f'enabled at {rate} ticks per second':
        raise ValueError('missing probe or incompatible clock')
    previous = None
    for line in rows:
        span, rest = line.split(' ', 1)
        start, end = map(int, span.split('..'))
        if not 0 < start < end or (previous and previous.end != start):
            raise ValueError('missing or non-monotone path window')
        counts = {}
        for i, group in enumerate(GROUPS):
            fields = (reading(rows) if i else rest).split()
            if fields[::2] != group.split():
                raise ValueError(f'wrong fields in {group}')
            counts.update(zip(fields[::2], map(int, fields[1::2]), strict=True))
        times = {}
        for name in TIMERS:
            match = re.fullmatch(name + r' (\d+) calls (\d+) ticks max (\d+)', reading(rows))
            if not match:
                raise ValueError(f'bad {name} reading')
            calls, ticks, peak = map(int, match.groups())
            if not peak <= ticks <= calls * peak:
                raise ValueError(f'inconsistent {name} duration')
            times[name] = calls, ticks, peak
        worker = re.fullmatch(r'offThreadTotals (\d+) builds (\d+) ticks max (\d+) other (\d+)', reading(rows))
        if not worker:
            raise ValueError('missing background counters')
        totals = tuple(map(int, worker.groups()))
        if previous and any(a > b for a, b in zip(previous.worker, totals)):
            raise ValueError('background counter reset')
        check(counts, times)
        previous = Window(start, end, counts, times, totals)
        yield previous


def check(counts, times):
    if any(v < 0 for v in counts.values()):
        raise ValueError('negative counter')
    ready = counts['success'] + counts['failure']
    samples = counts['samples']
    if (times['request'][0] != counts['requests'] or samples != times['update'][0]
            or ready + counts['pending'] != times['check'][0]
            or ready != counts['unmatched'] + times['toSuccess'][0] + times['toFailure'][0]
            or times['toSuccess'][0] > counts['success'] or times['toFailure'][0] > counts['failure']
            or counts['inFlight'] + counts['idleWithQueue'] > samples
            or counts['sumHigh'] + counts['sumRegular'] > samples * counts['maxDepth']):
        raise ValueError('inconsistent path counters')


def report(windows, start, end, rate):
    selected = [w for w in windows if start <= w.start and w.end <= end]
    if not selected:
        raise ValueError('no complete summaries in view')
    c = Counter()
    for w in selected:
        c.update(w.counts)
    print(f'{len(selected)} complete window(s), {(selected[-1].end - selected[0].start) / rate:.3f}s')
    c['maxDepth'] = max(w.counts['maxDepth'] for w in selected)
    for group in GROUPS:
        print(' '.join(f'{name} {c[name]}' for name in group.split()))
    for name in TIMERS:
        values = [w.times[name] for w in selected]
        n, ticks, peaks = zip(*values)
        if sum(n):
            print(f'{name} {sum(n)} total {sum(ticks)*1000/rate:.3f} ms '
                  f'mean {sum(ticks)*1000/rate/sum(n):.4f} max {max(peaks)*1000/rate:.4f}')
    i = windows.index(selected[0])
    before = windows[i-1].worker if i else (0, 0, 0, 0)
    calls, ticks, _, other = (v - b for v, b in zip(selected[-1].worker, before))
    print(f'off-thread builds {calls} total {ticks*1000/rate:.3f} ms other {other}')
    if c['lost'] or c['unmatched'] or other:
        print('Incomplete attribution. See lost, unmatched and other counts.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('windows', nargs='+', help='start:stop marks')
    parser.add_argument('--allow-missing-eyes', action='store_true')
    try:
        args = parser.parse_args()
        rate, _, marks, _ = frames.read_run(args.run, args.allow_missing_eyes, '1280x800')
        text = (args.run/'plugin-logs/OBNG.log').read_text(errors='replace')
        windows = list(parse(text.splitlines(), rate))
        for spec in args.windows:
            a, b = spec.split(':')
            print(args.run.name, spec)
            report(windows, marks[a], marks[b], rate)
    except (OSError, ValueError, KeyError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
