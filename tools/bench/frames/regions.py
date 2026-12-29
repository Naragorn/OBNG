#!/usr/bin/env python3
"""Compare engine heap counters with Linux mapping samples in the same slot."""

import argparse
from dataclasses import dataclass
from pathlib import Path
import re

import frames
import segments

HEAP = re.compile(r'Probe: heap range ([0-9A-Fa-f]{8})\.\.([0-9A-Fa-f]{8}) '
                  r'top (\d+) peak (\d+) blocks (\d+) free (\d+) tick (\d+)')
RATE = 10_000_000


@dataclass(frozen=True)
class Heap:
    start: int
    end: int
    top: int
    peak: int
    blocks: int
    free: int
    tick: int


def snapshots(lines):
    heaps = []
    for line in lines:
        if not line.startswith('Probe: heap range'):
            continue
        match = HEAP.fullmatch(line.strip())
        if not match:
            raise ValueError('bad heap summary')
        h = Heap(int(match[1], 16), int(match[2], 16), *map(int, match.groups()[2:]))
        if (not 0 < h.start < h.end or max(h.top, h.peak) > h.end - h.start
                or h.tick <= 0 or (heaps and h.tick <= heaps[-1].tick)):
            raise ValueError('invalid heap or time')
        if heaps and (h.start, h.end) != (heaps[0].start, heaps[0].end):
            raise ValueError('heap moved or changed size')
        heaps.append(h)
    if not heaps:
        raise ValueError('no heap summaries')
    return heaps


@dataclass
class Visit:
    tick: int
    heap: Heap
    inside: int = 0
    outside: int = 0
    crossing: int = 0
    mapped: int = 0

    def add(self, a, b, anon):
        lo, hi = self.heap.start, self.heap.end
        self.mapped += max(0, min(b, hi) - max(a, lo))
        if lo <= a and b <= hi:
            self.inside += anon
        elif b <= lo or a >= hi:
            self.outside += anon
        else:
            self.crossing += anon


def split(source, heaps, marks, rate):
    if rate != RATE:
        raise ValueError('QPC differs from the observer clock')
    selected = [k for k in marks if segments.LOOK.fullmatch(k)]
    visits = {}
    for mark, tick, end, start, stop, _, anon in segments.checked_regions(source):
        if mark not in visits:
            if mark not in marks or not 8 * RATE <= tick - marks[mark] <= 14 * RATE:
                raise ValueError(f'wrong mark time at {mark}')
            mid = (tick + end) // 2
            nearest = min(heaps, key=lambda h: abs(h.tick - mid))
            if abs(nearest.tick - mid) > 3 * RATE:
                raise ValueError(f'no near heap summary at {mark}')
            visits[mark] = Visit(mid, nearest)
        visits[mark].add(start, stop, anon)
    if list(visits) != selected:
        raise ValueError('unexpected or missing visits')
    return visits


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, help='slot folder under the run artifact root')
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    try:
        rate, _, marks, _ = frames.read_run(args.run, args.allow_missing_eyes)
        with (args.run / 'plugin-logs/OBNG.log').open(errors='replace') as f:
            heaps = snapshots(f)
        with (args.run.parent.parent / 'segments.csv').open() as f:
            visits = split(f, heaps, marks, rate)
    except (OSError, ValueError, KeyError) as err:
        parser.error(str(err))
    print(f'{args.run.name} heap {heaps[0].start:08X}..{heaps[0].end:08X} from {len(heaps)} summaries')
    print('mark map_minus_heap_s top_MiB peak_MiB blocks free mapped_MiB anonymous_MiB(all inside outside crossing)')
    for mark, v in visits.items():
        h = v.heap
        total = v.inside + v.outside + v.crossing
        print(mark, f'{(v.tick-h.tick)/rate:+.3f}', f'{h.top/2**20:.2f}', f'{h.peak/2**20:.2f}',
              h.blocks, h.free, f'{v.mapped/2**20:.2f}',
              *(f'{x/1024:.2f}' for x in (total, v.inside, v.outside, v.crossing)))


if __name__ == '__main__':
    main()
