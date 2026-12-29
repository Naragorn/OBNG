#!/usr/bin/env python3
"""Compare shader accumulator load in the same seconds of two desktop fights."""

import argparse
from collections import Counter
import math
from pathlib import Path
from statistics import fmean

import frames
import matched


def means(intervals):
    # The measured Swap is at the END of each interval. Do not count
    # either of the extra combat observations bracketing the second.
    if not intervals or any(b.objects is None for a, b in intervals):
        raise ValueError('need nonempty scene traces from both runs')
    return tuple(fmean(getattr(b, key) for _, b in intervals)
                 for key in ('objects', 'triangles', 'batches', 'pass_triangles'))


def comparable(a, b, percent):
    """Use the smaller mean in each field. Zero work cannot establish overlap."""
    if not math.isfinite(percent) or not 0 <= percent <= 100:
        raise ValueError('expected a finite tolerance from 0 to 100 percent')
    return all(min(x, y) > 0 and abs(x - y) * 100 <= percent * min(x, y)
               for x, y in zip(a, b, strict=True))


def select(left, right, actors, percent):
    if left[3] != right[3] or actors <= 0:
        raise ValueError('need a common resolution and positive actor count')
    limits = list(matched.view_limits(left, right))
    counts = Counter()
    groups = {name: ([], []) for name in (*matched.VIEWS[:-1], 'combat', 'similar')}
    common = []
    data = zip(limits, matched.periods(left, limits), matched.periods(right, limits), strict=True)
    for (view, second), (na, ta, a), (nb, tb, b) in data:
        if not (na == ta == nb == tb == {actors}):
            continue
        selected = ['combat', view]
        if comparable(means(a), means(b), percent):
            selected.append('similar')
            common.append((view, second))
        for name in selected:
            counts[name] += 1
            groups[name][0].extend(a)
            groups[name][1].extend(b)
    return len(limits), counts, groups, common


def compare(paths, desktop, actors, percent):
    if paths[0].samefile(paths[1]):
        raise ValueError('expected distinct runs')
    if len({(path / 'script.txt').read_bytes() for path in paths}) != 1:
        raise ValueError('scripts differ')
    left, right = [frames.read_run(p, desktop, '1280x800') for p in paths]
    total, counts, groups, common = select(left, right, actors, percent)
    print(f'{counts["combat"]}/{total} whole seconds with both counts at {actors}, '
          f'{len(common)} also within {percent:g}% on all four per-Swap means')
    print('run window seconds intervals objects triangles batches pass_triangles '
          'ms_mean p95 p99 worst late60 Swap outside')
    for group, traces in groups.items():
        if not counts[group]:
            continue
        for path, run, pairs in zip(paths, (left, right), traces, strict=True):
            metrics = frames.summarize(pairs, run[0], 60)
            print(path.name, group, counts[group], len(pairs),
                  *(f'{x:.2f}' for x in means(pairs)),
                  ('{mean:.3f} {p95:.3f} {p99:.3f} {worst:.3f} {over} '
                   '{swap:.3f} {outside:.3f}').format(**metrics))
    print('Similar load by view and second', common)
    return bool(common)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs=2, type=Path)
    parser.add_argument('--actors', type=int, default=50)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    parser.add_argument('--within', type=float, default=5, help='maximum percentage above the smaller mean')
    args = parser.parse_args()
    try:
        if not compare(args.paths, args.allow_missing_eyes, args.actors, args.within):
            raise SystemExit(2)
    except (OSError, ValueError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
