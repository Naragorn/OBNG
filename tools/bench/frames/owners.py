#!/usr/bin/env python3
"""Check interlocked changes for the first loaded model of one actor."""

import argparse
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import re

import frames
import roots

DROP = 0x004E1372


@dataclass(frozen=True)
class Event:
    tick: int
    caller: int
    thread: int
    delta: int
    count: int


def parse(lines):
    lines = iter(lines)
    head = re.fullmatch(r'actor ([0-9A-F]{8})', next(lines, '').strip())
    if not head or head[1] in ('00000000', 'FFFFFFFF'):
        raise ValueError('missing or invalid actor')
    events = []
    end = last_total = scanned = 0
    for line in lines:
        scan = re.fullmatch(r'scan (\d+) (\d+) (\d+)', line.strip())
        if scan:
            tick, drained, total = map(int, scan.groups())
            if tick <= end or drained != len(events) or drained > total or total < last_total:
                raise ValueError('bad scan')
            end, scanned, last_total = tick, drained, total
            continue
        row = re.fullmatch(r'(\d+) (\d+) ([0-9A-F]{8}) (\d+) (-?1) (-?\d+)', line.strip())
        if not row or int(row[1]) != len(events)+1 or not int(row[3], 16) or not int(row[4]):
            raise ValueError('incomplete or invalid event stream')
        events.append(Event(int(row[2]), int(row[3], 16), *map(int, row.groups()[3:])))
    if not events or len(events) != scanned or scanned != last_total:
        raise ValueError('empty, truncated or overfull owner trace')
    return int(head[1], 16), end, events


def match(first, end, events):
    if not first.created or not first.drop or end < first.drop:
        raise ValueError('incomplete first model lifetime')
    if min(v.tick for v in events) < first.created or max(v.tick for v in events) > end:
        raise ValueError('activity outside the measured interval')
    drops = [v for v in events if v.caller == DROP]
    if (len(drops) != 1 or drops[0].delta != -1 or drops[0].count != first.remaining or
            drops[0].tick > first.drop):
        raise ValueError('model release and trace disagree')
    return events.index(drops[0])


def report(events, release, rate):
    def row_counts(group):
        return Counter(v.caller for v in group if v.delta > 0), Counter(v.caller for v in group if v.delta < 0)

    group = events[:release+1]
    add, remove = row_counts(group)
    first = group[0].count - group[0].delta
    jumps = [v.count-u.count-v.delta for u, v in zip(group, group[1:]) if v.count != u.count+v.delta]
    print('through release', len(group), 'events on', len({v.thread for v in group}), 'threads,',
          f'{(group[-1].tick-group[0].tick)/rate:.4f} s')
    print('inferred start', first, 'last', group[-1].count, 'net', add.total()-remove.total(),
          'counter gaps', len(jumps), 'sum', sum(jumps), 'later events', len(events)-len(group))
    print('return address, increments, decrements, net')
    for address in sorted(set(add) | set(remove), key=lambda k: (-abs(add[k]-remove[k]), k)):
        print(f'{address:08X}', add[address], remove[address], add[address]-remove[address])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    try:
        rate, _, marks, _ = frames.read_run(args.run, args.allow_missing_eyes)
        path = args.run / 'plugin-logs'
        with (path / 'OBNGOwners.log').open() as f:
            actor, end, events = parse(f)
        with (path / 'OBNGRoots.log').open() as f:
            stop, rows = roots.parse(f)
        if 'done' not in marks or min(end, stop) < marks['done']-4*rate:
            raise ValueError('incomplete coverage')
        candidates = [i for i, v in rows.items() if v.form == actor]
        if not candidates:
            raise ValueError('unseen actor')
        index = min(candidates)
        release = match(rows[index], end, events)
        print(f'actor {actor:08X} model generation {index}')
        report(events, release, rate)
    except (OSError, ValueError, KeyError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
