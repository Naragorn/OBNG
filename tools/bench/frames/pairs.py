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
    frames_only = per == '-'
    if frames_only and window.timers:
        raise ValueError('frame-only comparison requires Timed off')
    n = window.timers.get(per, (0, 0))[0]
    if not frames_only and n <= 0:
        raise ValueError(f'no calls of {per}')
    first = bisect.bisect_right(ends, window.start) - 1
    last = bisect.bisect_left(ends, window.end)
    if first < 0 or last >= len(ends):
        raise ValueError('trace fails to cover summary')
    span = rows[first:last+1]
    if any(row.menu for row in span) or (not frames_only and abs(len(span)-2-n) > 3):
        raise ValueError(f'menu or mismatch between Swaps and {per}')
    _, kept = frames.select(span, {'start': window.start, 'end': window.end}, 'start', 'end', rate//20, None)
    if not kept:
        raise ValueError('empty guarded window')
    stats = frames.summarize(kept, rate, hz)
    values = {key: value/n for key, (_, value) in window.timers.items()}
    for key in ('mean', 'swap', 'outside'):
        values['frame.' + key] = stats[key]
    return values, kept


def adjacent(groups):
    # Anchor pairs at the first whole period of each view. Never pair
    # across a turn or move the anchor after a missed timer tick.
    previous_end = None
    for periods in groups:
        first = previous = None
        for window in periods:
            if previous_end and previous_end > window.start:
                raise ValueError('overlapping or reversed views')
            if previous and (previous.end != window.start or previous.mode == window.mode):
                raise ValueError('expected consecutive alternating summaries')
            previous = window
            previous_end = window.end
            if first is None:
                first = window
            else:
                yield first, window
                first = None
        if previous is None:
            raise ValueError('no complete summaries in view')
        if first:
            yield first, None


def compare(periods, rows, rate, per, hz, *, other_views=(), delayed=None):
    ends = [row.end for row in rows]
    pooled = {'off': [], 'on': []}
    pairs = []
    unpaired = 0
    keys = None
    for first, second in adjacent([periods, *other_views]):
        if not ends or first.start < ends[0] or (second or first).end > ends[-1]:
            raise ValueError('trace fails to cover summary')
        if not second:
            unpaired += 1
            continue
        if delayed is not None:
            lengths = [(w.end-w.start)/rate for w in (first, second)]
            if all(0.8 <= d <= 1.2 or 1.8 <= d <= 2.2 for d in lengths) and max(lengths) >= 1.8:
                delayed.append(first.start)
                continue
        data = {}
        for window in (first, second):
            values, kept = sample(window, rows, ends, rate, per, hz)
            if keys is not None and keys != values.keys():
                raise ValueError('timer set changed')
            keys = values.keys()
            data[window.mode] = values
            pooled[window.mode].extend(kept)
        pairs.append((data['off'], data['on']))
    if len(pairs) < 2:
        raise ValueError('need at least two complete pairs')
    return pairs, {mode: frames.summarize(seq, rate, hz) for mode, seq in pooled.items()}, unpaired


def between(periods, marks, spec, skip):
    a, b = spec.split(':')
    lo, hi = marks[a]+skip, marks[b]
    if any(marks[a] < tick < hi for tick in marks.values()):
        raise ValueError('intervening mark')
    return [w for w in periods if lo <= w.start and w.end <= hi]


def report(pairs, pooled, remainder):
    print(f'{len(pairs)} pairs, trailing periods excluded {remainder}')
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
    parser.add_argument('per', help='timer firing once per step, or - for frames alone with Timed off')
    parser.add_argument('--skip-after', type=float, default=7)
    parser.add_argument('--hz', type=float, default=60)
    parser.add_argument('--also', action='append', default=[], help='another start:stop in chronological order')
    parser.add_argument('--exclude-delays', action='store_true',
                        help='exclude the whole pair when a summary took two seconds, report its tick')
    parser.add_argument('--size', default='1280x800')
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    if not math.isfinite(args.hz) or args.hz <= 0 or not math.isfinite(args.skip_after) or args.skip_after < 0:
        parser.error('expected a positive rate and a nonnegative exclusion')
    try:
        rate, rows, marks, _ = frames.read_run(args.run, args.allow_missing_eyes, args.size)
        with (args.run / 'plugin-logs/OBNG.log').open(errors='replace') as log:
            periods = list(windows(log, args.label))
        views = [between(periods, marks, spec, round(rate*args.skip_after)) for spec in (args.window, *args.also)]
        delayed = [] if args.exclude_delays else None
        result = compare(views[0], rows, rate, args.per, args.hz, other_views=views[1:], delayed=delayed)
        if delayed is not None:
            print(f'{len(delayed)} delayed pairs excluded at ticks {delayed}')
        report(*result)
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
