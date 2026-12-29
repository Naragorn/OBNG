#!/usr/bin/env python3
"""Compare live allocation requests at marked revisits, never for frame timing."""

import argparse
from dataclasses import dataclass
from pathlib import Path
import re

import frames
import returns


@dataclass
class Sample:
    begin: int
    end: int
    base: int
    size: int
    top: int
    peak: int
    blocks: int
    free: int
    lost: int
    unmatched: int
    overflow: int
    count: int
    total: int
    sites: dict

    @property
    def tick(self):
        return (self.begin + self.end) // 2

    def validate(self, last):
        if (self.begin <= last or self.begin > self.end or self.base + self.size >= 2**32 or
                max(self.top, self.peak) > self.size or self.lost or self.overflow):
            raise ValueError(f'bad clock, heap or table losses at {self.begin} '
                             f'(missed allocations {self.lost}, site overflows {self.overflow})')
        if (sum(n for n, _ in self.sites.values()) != self.count or
                sum(size for _, size in self.sites.values()) != self.total):
            raise ValueError('site totals disagree')


def parse(lines, actors=False, focus=None):
    lines = iter(lines)
    if focus is not None:
        if actors or not re.fullmatch('[0-9A-F]{8}', focus) or focus in ('00000000', 'FFFFFFFF'):
            raise ValueError('invalid focus ID or mixed key domains')
        if next(lines, '').strip() != 'focus-sites ' + focus:
            raise ValueError('missing or wrong focus ID')
    if actors and next(lines, '').strip() != 'actor-scopes':
        raise ValueError('missing actor scope header')
    block = None
    samples = []
    for line in lines:
        if block is None:
            if not re.fullmatch(r'begin( [0-9]+){13}', line.strip()):
                raise ValueError('missing or malformed begin')
            block = Sample(*map(int, line.split()[1:]), {})
        elif line.strip() == 'end':
            block.validate(samples[-1].end if samples else 0)
            samples.append(block)
            block = None
        else:
            m = re.fullmatch(r'([A-F0-9]{8}) ([1-9]\d*) (\d+)', line.strip())
            if not m or int(m[1], 16) == 0 or m[1] in block.sites:
                raise ValueError('malformed or duplicate allocation site')
            block.sites[m[1]] = (int(m[2]), int(m[3]))
    if block or not samples:
        raise ValueError('empty or partial allocation trace')
    return samples


def visits(samples, marks, rate):
    out = {}
    for mark, stop in returns.visits(marks):
        target = marks[mark] + 9 * rate
        sample = min(samples, key=lambda row: abs(row.tick - target))
        if (abs(sample.tick - target) > 3 * rate or sample.begin < marks[mark] or
                sample.end >= marks[stop] or not sample.base or not sample.size):
            raise ValueError(f'invalid sample at {mark}')
        out[mark] = sample
    if len({(v.base, v.size) for v in out.values()}) != 1:
        raise ValueError('heap moved or changed size')
    return out


def changes(rows, field):
    keys = set().union(*(s.sites for s in rows))
    values = {k: [r.sites.get(k, (0, 0))[field] for r in rows] for k in keys}
    return sorted(((v[-1] - v[0], k, v) for k, v in values.items()), reverse=True)


def report(samples, marks, rate, prefix, limit, actors=False, focus=None):
    kept = visits(samples, marks, rate)
    print('mark start_s scan_ms in_use tracked unmatched requested_MiB delta_blocks')
    for key, s in kept.items():
        live = s.blocks - s.free
        print(key, f'{(s.begin-marks[key])/rate:.3f}', f'{(s.end-s.begin)*1000/rate:.2f}',
              live, s.count, s.unmatched, f'{s.total/2**20:.3f}', live-s.count)
    group = [s for name, s in kept.items() if name.startswith(prefix)]
    if len(group) < 2:
        raise ValueError('need two visits to compare')
    if focus is not None:
        print('only for reference', focus, 'with other calls in FFFFFFFF')
    if actors or focus is not None:
        for index, row in enumerate(group, 1):
            attributed = {id_: c for id_, c in row.sites.items() if id_ != 'FFFFFFFF'}
            print(f'{prefix} {index}, actor scopes', len(attributed), 'sites' if focus else 'IDs',
                  sum(n for n, _ in attributed.values()), 'requests',
                  sum(b for _, b in attributed.values()), 'bytes')
    key_label = 'reference ID' if actors else 'return address'
    for i, unit in enumerate(('blocks', 'requested bytes')):
        print(f'{prefix} {unit}, top increases from first to last. Delta, {key_label}, series')
        for change, key, values in changes(group, i)[:limit]:
            if change > 0:
                print(change, key, *values)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    parser.add_argument('--actors', action='store_true', help='require actor scopes, FFFFFFFF is unattributed')
    parser.add_argument('--focus', help='require return sites for a single eight-digit reference ID')
    parser.add_argument('--prefix', choices=('woods', 'repeat'), default='repeat')
    parser.add_argument('--limit', type=int, default=12)
    args = parser.parse_args()
    try:
        rate, _, marks, _ = frames.read_run(args.run, args.allow_missing_eyes)
        with (args.run / 'plugin-logs/OBNGHeap.log').open() as f:
            samples = parse(f, args.actors, args.focus)
        report(samples, marks, rate, args.prefix, args.limit, args.actors, args.focus)
    except (OSError, ValueError, KeyError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
