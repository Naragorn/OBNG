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


def view_limits(left, right, *rest):
    """Take whole seconds common to all runs, three seconds from each turn."""
    for start, stop in zip(VIEWS, VIEWS[1:]):
        lengths = []
        for rate, rows, marks, _ in (left, right, *rest):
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


def select(left, right, actors=50, all_targeting=False, by_view=False):
    if actors <= 0:
        raise ValueError('expected a positive actor count')
    if (left[1][0].objects is None) != (right[1][0].objects is None):
        raise ValueError('different frame observer layouts')
    if left[3] != right[3]:
        raise ValueError('render dimensions differ')
    limits = list(view_limits(left, right))
    counts = Counter()
    active = f'active{actors}'
    groups = {name: ([], []) for name in ('whole', active, 'sameTargets')}
    if by_view:
        groups.update((view, ([], [])) for view in VIEWS[:-1])
    common = []
    data = zip(limits, periods(left, limits), periods(right, limits), strict=True)
    for (view, second), (na, ta, a), (nb, tb, b) in data:
        names = ['whole']
        if na == nb == {actors}:
            names.append(active)
            if ta == tb and len(ta) == 1 and (not all_targeting or ta == {actors}):
                names.append('sameTargets')
                if by_view:
                    names.append(view)
                common.append((view, second, next(iter(ta))))
        for name in names:
            counts[name] += 1
            groups[name][0].extend(a)
            groups[name][1].extend(b)
    return counts, groups, common


def four_runs(runs, actors):
    # Intersect complete seconds across A, B, B, A at one clock frequency.
    if len(runs) != 4 or actors <= 0:
        raise ValueError('expected four runs and a positive actor count')
    if len({run[1][0].objects is None for run in runs}) != 1:
        raise ValueError('different frame observer layouts')
    if len({(run[0], run[3]) for run in runs}) != 1:
        raise ValueError('render dimensions or clock frequencies differ')
    left = list(view_limits(*runs[:2]))
    right = set(view_limits(*runs[2:]))
    limits = [when for when in left if when in right]
    accepted, kept = [], [[] for run in runs]
    for when, *observations in zip(limits, *(periods(run, limits) for run in runs), strict=True):
        if all(active == targets == {actors} for active, targets, _ in observations):
            accepted.append(when)
            for group, (_, _, pairs) in zip(kept, observations, strict=True):
                group.extend(pairs)
    return len(limits), accepted, kept


def compare_four(paths, desktop, actors):
    if len({path.resolve() for path in paths}) != 4:
        raise ValueError('expected four distinct runs')
    if len({(path / 'script.txt').read_bytes() for path in paths}) != 1:
        raise ValueError('scripts differ')
    runs = [frames.read_run(run, desktop, '1280x800') for run in paths]
    total, accepted, groups = four_runs(runs, actors)
    print(f'{len(accepted)} of {total} seconds at {actors} active and targeting across all four')
    print('By view', dict(Counter(view for view, second in accepted)))
    if not accepted:
        return False
    both = (groups[0] + groups[3], groups[1] + groups[2])
    names = [path.name for path in paths] + ['A pooled', 'B pooled']
    for name, group in zip(names, [*groups, *both], strict=True):
        s = frames.summarize(group, runs[0][0], 60)
        print(name, ('{n} intervals {fps:.2f} FPS, ms {mean:.3f}/{p95:.3f}/{p99:.3f}/{worst:.3f} '
                     'over {over}').format(**s))
    print('Matched (view, second)', accepted)
    return True


def compare(left, right, desktop, actors=50, all_targeting=False, by_view=False):
    if left.samefile(right):
        raise ValueError('expected two different runs')
    if (left / 'script.txt').read_bytes() != (right / 'script.txt').read_bytes():
        raise ValueError('scripts differ')
    runs = [frames.read_run(run, desktop, '1280x800') for run in (left, right)]
    a, b = [positions((run / 'OBVR.log').read_text(errors='replace')) for run in (left, right)]
    print('Feet separation in game units', {m: round(math.dist(a[m], b[m]), 2) for m in a})
    counts, groups, exact = select(*runs, actors, all_targeting, by_view)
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
    parser.add_argument('--actors', type=int, default=50, help='require exactly this many active combatants')
    parser.add_argument('--all-targeting', action='store_true', help='also require every combatant to target the player')
    parser.add_argument('--by-view', action='store_true', help='split matching intervals by turn mark')
    parser.add_argument('--abba', type=Path, nargs=2, metavar=('B2', 'A2'),
                        help='also intersect all four, requiring both counts at the requested number')
    args = parser.parse_args()
    if not compare(args.left, args.right, args.allow_missing_eyes, args.actors, args.all_targeting, args.by_view):
        print(f'No comparable full second with {args.actors} active and the requested player target count.')
        raise SystemExit(2)
    if args.abba and not compare_four([args.left, args.right, *args.abba], args.allow_missing_eyes, args.actors):
        raise SystemExit(2)
