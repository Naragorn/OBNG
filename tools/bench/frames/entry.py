#!/usr/bin/env python3
"""Separate the instrumented spawn from the first six seconds of settled combat."""

import argparse
import bisect
from dataclasses import dataclass
from pathlib import Path

import controls
import frames


@dataclass(frozen=True)
class Entry:
    spawn: list
    settled: list
    dispatch: tuple
    first: int | None
    held: bool


def select(rows, rate, marks, actors, tick):
    """Use complete intervals, including both intervals touching the spawn window."""
    start, opening = marks['wave50'], marks['opening50']
    split, stop = start + 3 * rate, start + 9 * rate
    if rate <= 0 or actors <= 0 or not start < tick < split < stop < opening:
        raise ValueError('bad dispatch or short opening')
    if any(start < t <= stop for t in marks.values()):
        raise ValueError('extra mark in the entry window')
    ends = [r.end for r in rows]  # ordered by frames.decode
    if not ends or ends[0] > start or ends[-1] < stop:
        raise ValueError('incomplete entry capture')
    begin = bisect.bisect_right(ends, start)
    middle = bisect.bisect_left(ends, split)
    last = bisect.bisect_right(ends, stop)
    bracket = bisect.bisect_left(ends, stop)
    before = rows[begin-1]
    if before.active or before.targeting:
        raise ValueError('already fighting at the spawn mark')
    if any(x.menu for x in rows[begin-1:bracket+1]):
        raise ValueError('menu during entry')
    if last <= middle + 1:
        raise ValueError('no complete interval after the spawn')

    def full(x):
        return x.active == x.targeting == actors

    def pairs(lo, hi):
        return list(zip(rows[lo-1:hi-1], rows[lo:hi], strict=True))

    event = bisect.bisect_left(ends, tick)
    first = next((x.end for x in rows[begin:last] if full(x)), None)
    guard = bisect.bisect_right(ends, split) - 1
    held = all(full(x) for x in rows[guard:bracket+1])
    return Entry(pairs(begin, middle+1), pairs(middle+1, last),
                 (rows[event-1], rows[event]), first, held)


def detail(pair, mark, rate):
    a, b = pair
    ticks = b.end-mark, b.end-a.end, b.end-b.begin, b.begin-a.end
    return ' '.join(f'{t * 1000 / rate:.3f}' for t in ticks) + f' {b.active} {b.targeting}'


def report(path, actors, allow_missing_eyes):
    rate, rows, marks, _ = frames.read_run(path, allow_missing_eyes, '1280x800')
    data = (path / 'plugin-logs/OBNGArena.log').read_text()
    tick = controls.arena(data, marks, actors)
    entry = select(rows, rate, marks, actors, tick)
    start = marks['wave50']
    first = 'absent' if entry.first is None else f'{(entry.first-start)*1000/rate:.3f}'
    print(path.name, f'dispatch_ms {(tick-start)*1000/rate:.3f} first_full_ms {first} held {entry.held}')
    print('event end_ms interval_ms Swap_ms outside_ms active targeting')
    print('dispatch', detail(entry.dispatch, start, rate))
    windows = (('spawn', entry.spawn), ('settled', entry.settled))
    for label, pairs in windows:
        worst = max(pairs, key=lambda p: p[1].end - p[0].end)
        print(label + '_worst', detail(worst, start, rate))
    print('window intervals mean p95 p99 worst late60 active targeting')
    for label, pairs in windows:
        summary = frames.summarize(pairs, rate, 60)
        print(label, ('{n} {mean:.3f} {p95:.3f} {p99:.3f} {worst:.3f} '
                      '{over} {active} {targeting}').format(**summary))
    return entry.held


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='+', type=Path)
    parser.add_argument('--actors', type=int, choices=(50, 64), default=50)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    held = True
    for path in args.paths:
        try:
            held &= report(path, args.actors, args.allow_missing_eyes)
        except (ValueError, KeyError, OSError) as exc:
            parser.error(f'{path.name} {exc}')
    if not held:
        parser.error('the two counts did not hold throughout the settled exposure')


if __name__ == '__main__':
    main()
