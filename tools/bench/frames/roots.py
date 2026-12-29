#!/usr/bin/env python3
"""Check loads, owner drops and actual frees from the harness-only root probe."""

import argparse
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import re

import frames


@dataclass(frozen=True)
class Root:
    form: int
    created: int
    drop: int
    remaining: int
    freed: int

    def follows(self, prior):
        if not self.form or not (self.created or self.drop):
            return False
        if not self.drop and self.remaining:
            return False
        if min(self.created, self.drop, self.freed) < 0:
            return False
        if self.drop and self.drop < self.created or self.freed and self.freed < self.created:
            return False
        return (not prior or
                (self.form == prior.form and self.created == prior.created and
                 (not prior.drop or (prior.remaining == self.remaining and prior.drop == self.drop)) and
                 (not prior.freed or prior.freed == self.freed)))


def parse(lines):
    last, now = 0, None
    prior = {}
    pending = None
    for line in lines:
        if pending is None:
            head = re.fullmatch(r'begin (\d+) 0 0 0', line.strip())
            if not head or int(head[1]) <= last:
                raise ValueError(f'bad clock, missed or ambiguous roots: {line.strip()}')
            now = int(head[1])
            pending = {}
        elif line.strip() == 'end':
            if not prior.keys() <= pending.keys():
                raise ValueError('lost root generation')
            prior, last = pending, now
            pending = None
        else:
            m = re.fullmatch(r'([1-9]\d*) ([0-9A-F]{8}) (\d+) (\d+) (-?\d+) (\d+)', line.strip())
            if not m:
                raise ValueError('bad root record')
            token = int(m[1])
            row = Root(int(m[2], 16), *map(int, m.groups()[2:]))
            if token in pending or not row.follows(prior.get(token)):
                raise ValueError('repeated or inconsistent root generation')
            pending[token] = row
    if pending is not None or not prior:
        raise ValueError('empty or partial root history')
    return last, prior


def state(row, at):
    if row.freed and row.freed <= at:
        return 'freed'
    if row.drop and row.drop <= at:
        return 'held' if row.remaining > 0 else 'zero' if row.remaining == 0 else 'negative'
    return 'loaded' if 0 < row.created <= at else 'unknown'


def release_delays(rows, rate):
    """Only observed, nonnegative drops followed by a free of that generation."""
    if rate <= 0:
        raise ValueError('invalid clock frequency')
    delays = {'zero': [], 'positive': []}
    for v in rows.values():
        if v.remaining >= 0 and 0 < v.drop <= v.freed:
            delays['positive' if v.remaining else 'zero'].append((v.freed - v.drop) * 1e6 / rate)
    return delays


def report(history, marks, rate, actor):
    end, rows = history
    if 'done' not in marks or end < marks['done'] - 4*rate:
        raise ValueError('incomplete coverage')
    if actor is not None:
        rows = {k: v for k, v in rows.items() if v.form == actor}
    if not rows:
        raise ValueError('no matching roots')
    ids = {v.form for v in rows.values()}
    print(len(rows), 'generations for', len(ids), 'references')
    counts = Counter((v.remaining, bool(v.freed)) for v in rows.values() if v.drop)
    print('drops by (remaining, later free)', dict(sorted(counts.items())))
    print('unseen loads', sum(not v.created for v in rows.values()),
          'free before sampled drop', sum(0 < v.freed < v.drop for v in rows.values()))
    for kind, us in release_delays(rows, rate).items():
        if us:
            print(f'{kind} drop to observed free, {len(us)} samples in us, '
                  f'min {min(us):.2f} mean {sum(us)/len(us):.2f} max {max(us):.2f}')
    print('mark loaded freed dropped_with_count dropped_at_zero negative')
    for mark, tick in marks.items():
        if re.fullmatch(r'market|(?:woods|repeat)\d*', mark):
            t = tick+9*rate
            if t > end:
                raise ValueError('incomplete visit')
            histogram = Counter(state(v, t) for v in rows.values())
            print(mark, *(histogram[k] for k in ('loaded', 'freed', 'held', 'zero', 'negative')))
    if actor is not None:
        for index, v in rows.items():
            print(index, f'{v.form:08X}', v.created, v.drop, v.remaining, v.freed)
    else:
        held = Counter(v.form for v in rows.values() if state(v, end) == 'held')
        print('most outstanding at last scan', [(f'{k:08X}', n) for k, n in held.most_common(12)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('--actor', type=lambda v: int(v, 16))
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    try:
        rate, _, marks, _ = frames.read_run(args.run, args.allow_missing_eyes)
        with (args.run / 'plugin-logs/OBNGRoots.log').open() as f:
            report(parse(f), marks, rate, args.actor)
    except (OSError, ValueError, KeyError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
