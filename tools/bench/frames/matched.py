#!/usr/bin/env python3
"""Compare full desktop fights and the same one-second combat exposures."""

import argparse
import bisect
from collections import Counter
import math
from pathlib import Path

import frames
import pose

VIEWS = ('return50', 'reverse50', 'front', 'rear', 'check50')


def positions(text):
    """Report the spawn and turn positions, without inferring the camera."""
    result = {}
    wanted = ('wave50', *VIEWS)
    current = None
    for line in text.splitlines():
        if mark := pose.MARK.match(line):
            current = mark[1]
        if current in wanted and (feet := pose.FEET.match(line)):
            if current in result:
                raise ValueError(f'duplicate position at {current}')
            result[current] = pose.coords(feet[1])
    if tuple(result) != wanted:
        raise ValueError('missing or misordered position')
    return result


def view_limits(left, right):
    """Take whole seconds common to both runs, three seconds from each turn."""
    for start, stop in zip(VIEWS, VIEWS[1:]):
        lengths = []
        for rate, rows, marks, _ in (left, right):
            if start not in marks or stop not in marks or marks[start] >= marks[stop]:
                raise ValueError(f'missing or reversed marks {start}, {stop}')
            if rows[0].end > marks[start] or rows[-1].end < marks[stop]:
                raise ValueError(f'trace fails to cover {start}, {stop}')
            lengths.append((marks[stop] - marks[start]) // rate)
        if min(lengths) < 7:
            raise ValueError(f'no complete second in {start}')
        for second in range(3, min(lengths) - 3):
            yield start, second


def periods(data, limits):
    rate, rows, marks, _ = data
    ends = [row.end for row in rows]
    for view, second in limits:
        lo = marks[view] + second * rate
        hi = lo + rate
        begin = bisect.bisect_right(ends, lo)
        stop = bisect.bisect_right(ends, hi)
        if stop <= begin:
            raise ValueError(f'whole second without a Swap at {view}+{second}')
        # Count each interval once by its ending Swap. Include the two
        # bracketing observations when testing the combat state.
        bound = bisect.bisect_left(ends, hi)
        observed = rows[begin-1:bound+1]
        if any(f.menu for f in observed):
            raise ValueError(f'menu during combat at {view}+{second}')
        active = {f.active for f in observed}
        targets = {f.targeting for f in observed}
        yield active, targets, list(zip(rows[begin-1:stop-1], rows[begin:stop]))


def select(left, right):
    if left[3] != right[3]:
        raise ValueError('render dimensions differ')
    limits = list(view_limits(left, right))
    counts = Counter()
    groups = {name: ([], []) for name in ('whole', 'active50', 'sameTargets')}
    common = []
    data = zip(limits, periods(left, limits), periods(right, limits), strict=True)
    for (view, second), (na, ta, a), (nb, tb, b) in data:
        names = ['whole']
        if na == nb == {50}:
            names.append('active50')
            if ta == tb and len(ta) == 1:
                names.append('sameTargets')
                common.append((view, second, next(iter(ta))))
        for name in names:
            counts[name] += 1
            groups[name][0].extend(a)
            groups[name][1].extend(b)
    return counts, groups, common


def compare(left, right, desktop):
    if left.samefile(right):
        raise ValueError('expected two different runs')
    if (left / 'script.txt').read_bytes() != (right / 'script.txt').read_bytes():
        raise ValueError('scripts differ')
    runs = [frames.read_run(run, desktop, '1280x800') for run in (left, right)]
    a, b = [positions((run / 'OBVR.log').read_text(errors='replace')) for run in (left, right)]
    print('Feet separation in game units', {m: round(math.dist(a[m], b[m]), 2) for m in a})
    counts, groups, exact = select(*runs)
    for group, traces in groups.items():
        print(group, counts[group], 'common seconds')
        for run, data, trace in zip((left, right), runs, traces, strict=True):
            if trace:
                s = frames.summarize(trace, data[0], 60)
                print(run.name, ('{n} intervals {fps:.2f} FPS, ms {mean:.3f}/{p95:.3f}/{p99:.3f}/{worst:.3f} '
                                 'over {over} active {active} PC {targeting}').format(**s))
    print('Matched (view, second, targeting)', exact)
    return bool(exact)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('left', type=Path)
    parser.add_argument('right', type=Path)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    if not compare(args.left, args.right, args.allow_missing_eyes):
        print('No comparable full second with 50 active and the same player target count.')
        raise SystemExit(2)
