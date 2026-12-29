#!/usr/bin/env python3
"""Compare shader accumulator load in the same seconds of desktop fights."""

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


def validate_percent(percent):
    if not math.isfinite(percent) or not 0 <= percent <= 100:
        raise ValueError('expected a finite tolerance from 0 to 100 percent')


def comparable(a, b, percent):
    """Use the smaller mean in each field. Zero work cannot establish overlap."""
    validate_percent(percent)
    return all(min(x, y) > 0 and abs(x - y) * 100 <= percent * min(x, y)
               for x, y in zip(a, b, strict=True))


def select_many(runs, actors, percent):
    if len(runs) < 2 or len({run[3] for run in runs}) != 1 or actors <= 0:
        raise ValueError('need two or more runs, a common resolution and positive actor count')
    if any(run[1][0].objects is None for run in runs):
        raise ValueError('need scene traces from all runs')
    validate_percent(percent)
    limits = list(matched.view_limits(*runs))
    counts = Counter()
    groups = {name: tuple([] for _ in runs) for name in (*matched.VIEWS[:-1], 'combat', 'similar')}
    common = []
    data = zip(limits, *(matched.periods(run, limits) for run in runs), strict=True)
    for (view, second), *observations in data:
        if not all(active == targeting == {actors} for active, targeting, _ in observations):
            continue
        selected = ['combat', view]
        # Check the widest separation of any two runs for each field.
        columns = tuple(zip(*(means(pairs) for _, _, pairs in observations), strict=True))
        if comparable(map(min, columns), map(max, columns), percent):
            selected.append('similar')
            common.append((view, second))
        for name in selected:
            counts[name] += 1
            for dest, (_, _, pairs) in zip(groups[name], observations, strict=True):
                dest.extend(pairs)
    return len(limits), counts, groups, common


def select(left, right, actors, percent):
    return select_many([left, right], actors, percent)


def reverse_pairs(runs):
    if len(runs) not in (4, 6):
        raise ValueError('expected runs in A B B A or A B C C B A order')
    if len({run[0] for run in runs}) != 1:
        raise ValueError('pooled runs need a common clock frequency')
    return [(i, len(runs) - 1 - i) for i in range(len(runs) // 2)]


def budget_counts(pairs, rate):
    """Exclusive categories using the actual ending Swap and a 60 Hz frame budget."""
    if not pairs or rate <= 0:
        raise ValueError('need intervals and a positive clock rate')
    counts = Counter()
    for a, b in pairs:
        if not a.end <= b.begin < b.end:
            raise ValueError('overlap or invalid Swap')
        if (b.end - a.end) * 60 <= rate:
            key = 'met'
        else:
            swap = (b.end - b.begin) * 60 > rate
            outside = (b.begin - a.end) * 60 > rate
            if swap:
                key = 'both' if outside else 'swap'
            else:
                key = 'outside' if outside else 'sum'
        counts[key] += 1
    return counts


def report(label, group, seconds, pairs, rate, budget=False):
    metrics = frames.summarize(pairs, rate, 60)
    print(label, group, seconds, len(pairs),
          *(f'{x:.2f}' for x in means(pairs)),
          ('{mean:.3f} {p95:.3f} {p99:.3f} {worst:.3f} {over} '
           '{swap:.3f} {outside:.3f} {fps:.2f}').format(**metrics))
    if budget:
        counts = budget_counts(pairs, rate)
        print('budget60', label, group, *(counts[k] for k in ('met', 'sum', 'swap', 'outside', 'both')))


def compare(paths, desktop, actors, percent, paired=False, budget=False):
    if len({path.resolve() for path in paths}) != len(paths):
        raise ValueError('expected distinct runs')
    if not paired and len(paths) != 2:
        raise ValueError('expected two runs or --paired for a reversed series')
    if len({(path / 'script.txt').read_bytes() for path in paths}) != 1:
        raise ValueError('scripts differ')
    runs = [frames.read_run(p, desktop, '1280x800') for p in paths]
    indices = reverse_pairs(runs) if paired else []
    total, counts, groups, common = select_many(runs, actors, percent)
    print(f'{counts["combat"]}/{total} whole seconds with both counts at {actors}, '
          f'{len(common)} also within {percent:g}% on all four per-Swap means')
    print('run window seconds intervals objects triangles batches pass_triangles '
          'ms_mean p95 p99 worst late60 Swap outside FPS')
    if budget:
        print('budget60 run window met sum_only Swap_only outside_only both')
    for group, traces in groups.items():
        if not counts[group]:
            continue
        for path, run, pairs in zip(paths, runs, traces, strict=True):
            report(path.name, group, counts[group], pairs, run[0], budget)
        for i, j in indices:
            report(f'pooled-{"ABC"[i]}', group, counts[group] * 2, traces[i] + traces[j], runs[i][0], budget)
    print('Similar load by view and second', common)
    return bool(common)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='+', type=Path)
    parser.add_argument('--paired', action='store_true', help='combine A B B A or A B C C B A in that order')
    parser.add_argument('--actors', type=int, default=50)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    parser.add_argument('--within', type=float, default=5, help='maximum percentage above the smaller mean')
    parser.add_argument('--budget', action='store_true', help='split 60 Hz misses by Swap and outside time')
    args = parser.parse_args()
    try:
        if not compare(args.paths, args.allow_missing_eyes, args.actors, args.within, args.paired, args.budget):
            raise SystemExit(2)
    except (OSError, ValueError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
