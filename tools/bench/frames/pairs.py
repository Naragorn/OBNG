#!/usr/bin/env python3
"""Pair adjacent one-second switches against desktop frames and Timed counters."""

import argparse
import bisect
import math
from pathlib import Path
import re
import statistics
from typing import NamedTuple

import frames


class Window(NamedTuple):
    start: int
    end: int
    mode: str
    timers: dict


def windows(lines, label):
    # The switch line describes the preceding period. Its counters follow
    # immediately afterwards, before the next switch, in the same summary.
    edge = re.compile(re.escape(label) + r': (on|off) until tick (\d+)$')
    timer = re.compile(r'Timed (\w+) 0x[\da-f]+ - (\d+) calls, ([\d.]+) ms in all ', re.I)
    current = None
    for line in lines:
        match = edge.match(line)
        if match:
            tick = int(match[2])
            if current is not None:
                if tick <= current.end:
                    raise ValueError('switch clock did not advance')
                if current.start:
                    yield current
            current = Window(current.end if current else 0, tick, match[1], {})
            continue
        match = timer.match(line)
        if match and current:
            if match[1] in current.timers:
                raise ValueError(f'duplicate timer {match[1]}')
            current.timers[match[1]] = (int(match[2]), float(match[3]))
    if current and current.start:
        yield current


def sample(window, rows, ends, rate, per, hz):
    if not 0.8 * rate <= window.end - window.start <= 1.2 * rate:
        raise ValueError('expected one-second summary periods')
    n = window.timers.get(per, (0, 0))[0]
    if n <= 0:
        raise ValueError(f'no calls of {per}')
    first = bisect.bisect_right(ends, window.start) - 1
    last = bisect.bisect_left(ends, window.end)
    if first < 0 or last >= len(ends):
        raise ValueError('trace fails to cover summary')
    span = rows[first:last+1]
    if any(row.menu for row in span) or abs(len(span)-2-n) > 3:
        raise ValueError(f'menu or mismatch between Swaps and {per}')
    _, kept = frames.select(span, {'start': window.start, 'end': window.end}, 'start', 'end', rate//20, None)
    if not kept:
        raise ValueError('empty guarded window')
    stats = frames.summarize(kept, rate, hz)
    values = {key: value/n for key, (_, value) in window.timers.items()}
    for key in ('mean', 'swap', 'outside'):
        values['frame.' + key] = stats[key]
    return values, kept


def compare(periods, rows, rate, per, hz):
    ends = [row.end for row in rows]
    pooled = {'off': [], 'on': []}
    pairs = []
    previous = None
    pending = {}
    keys = None
    for window in periods:
        if previous and (previous.end != window.start or previous.mode == window.mode):
            raise ValueError('expected consecutive alternating summaries')
        previous = window
        data, kept = sample(window, rows, ends, rate, per, hz)
        if keys is not None and keys != data.keys():
            raise ValueError('timer set changed')
        keys = data.keys()
        pending[window.mode] = (data, kept)
        if len(pending) == 2:
            pairs.append((pending['off'][0], pending['on'][0]))
            for mode in pooled:
                pooled[mode].extend(pending[mode][1])
            pending.clear()
    if len(pairs) < 2:
        raise ValueError('need at least two complete pairs')
    return pairs, {mode: frames.summarize(seq, rate, hz) for mode, seq in pooled.items()}, len(pending)


def report(pairs, pooled, remainder):
    print(f'{len(pairs)} pairs, {remainder} trailing period excluded')
    for mode, stats in pooled.items():
        print(mode, ('{n} frames active {active} PC {targeting} mean {mean:.4f} '
                     'p95 {p95:.4f} p99 {p99:.4f} worst {worst:.4f} over {over}').format(**stats))
    print('ms per step                off       on    delta  pair SE   lower')
    for label in pairs[0][0]:
        off = statistics.mean(a[label] for a, _ in pairs)
        on = statistics.mean(b[label] for _, b in pairs)
        delta = [b[label] - a[label] for a, b in pairs]
        se = statistics.stdev(delta)/math.sqrt(len(delta))
        lower = sum(d < 0 for d in delta)
        print(f'{label:21} {off:8.4f} {on:8.4f} {on-off:8.4f} {se:8.4f} {lower:6d}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('window', help='start:stop marks')
    parser.add_argument('label', help='switch log prefix')
    parser.add_argument('per', help='name of the timer firing once per game step')
    parser.add_argument('--skip-after', type=float, default=7)
    parser.add_argument('--hz', type=float, default=60)
    parser.add_argument('--size', default='1280x800')
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    if not math.isfinite(args.hz) or args.hz <= 0 or not math.isfinite(args.skip_after) or args.skip_after < 0:
        parser.error('expected a positive rate and a nonnegative exclusion')
    try:
        rate, rows, marks, _ = frames.read_run(args.run, args.allow_missing_eyes, args.size)
        a, b = args.window.split(':')
        lo, hi = marks[a]+round(rate*args.skip_after), marks[b]
        if any(marks[a] < tick < hi for tick in marks.values()):
            raise ValueError('intervening mark')
        with (args.run / 'plugin-logs/OBNG.log').open(errors='replace') as log:
            periods = (w for w in windows(log, args.label) if lo <= w.start and w.end <= hi)
            report(*compare(periods, rows, rate, args.per, args.hz))
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
