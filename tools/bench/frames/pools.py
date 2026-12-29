#!/usr/bin/env python3
"""Check PoolOrder diagnostics and locate the longest page releases."""

import argparse
import bisect
from pathlib import Path
import re
from typing import NamedTuple

import frames

SORT = re.compile(
    r'PoolOrder: mode (\d+) sorts (\d+) blocks (\d+) indexed (\d+) / (\d+) mismatches (\d+) '
    r'fallback small (\d+) shape (\d+) chain (\d+) capacity (\d+) busy (\d+) total ([\d.]+) ms '
    r'longest ([\d.]+) ms at (\d+) for (\d+) blocks size (\d+)')
SUMMARY = re.compile(r'the release skipped \d+, run (\d+) \(([\d.]+) ms, longest ([\d.]+) ms\)')
PEAK = re.compile(r'PoolOrder: longest release ([\d.]+) ms at (\d+) committed bytes (\d+) to (\d+)')


class Peak(NamedTuple):
    ms: float
    tick: int
    before: int
    after: int


def totals(lines):
    mode = None
    stats = dict.fromkeys(('sorts', 'blocks', 'used', 'indexed', 'small', 'shape', 'chain',
                           'capacity', 'sort_ms', 'sort_max', 'runs', 'release_ms'), 0)
    peaks = []
    pending = None
    for line in lines:
        if init := re.fullmatch(r'PoolOrder: mode ([012]) at 0x00402697, workspace \d+ bytes, event timing on', line):
            if mode is not None:
                raise ValueError('duplicate installation')
            mode = int(init[1])
        elif part := SORT.fullmatch(line):
            counts = list(map(int, part.groups()[:11]))
            setting, n, blocks, used, indexed, mismatch, small, shape, chain, capacity, busy = counts
            if (mode != setting or mismatch or busy or used > n or indexed > blocks
                    or used + small + shape + chain + capacity != (n if mode else 0)):
                raise ValueError(f'wrong mode, counter, mismatch or reentry: {line}')
            for key, count in zip(('sorts', 'blocks', 'used', 'indexed', 'small', 'shape', 'chain', 'capacity'),
                                  (n, blocks, used, indexed, small, shape, chain, capacity), strict=True):
                stats[key] += count
            stats['sort_ms'] += float(part[12])
            stats['sort_max'] = max(stats['sort_max'], float(part[13]))
        elif event := PEAK.fullmatch(line):
            if pending:
                raise ValueError('multiple peaks before summary')
            pending = Peak(float(event[1]), *map(int, event.groups()[1:]))
        elif line.startswith('PoolOrder:'):
            raise ValueError(f'unrecognized pool diagnostic: {line}')
        elif line.startswith('Route: pool page release ('):
            info = SUMMARY.search(line)
            if not info or bool(int(info[1])) != bool(pending):
                raise ValueError(f'missing release duration or event: {line}')
            stats['runs'] += int(info[1])
            stats['release_ms'] += float(info[2])
            if pending:
                if pending.ms != float(info[3]):
                    raise ValueError('release event and summary disagree')
                peaks.append(pending)
                pending = None
    if pending or not stats['sorts'] or not peaks or (mode and not stats['indexed']):
        raise ValueError('incomplete or empty measurement')
    return mode, stats, peaks


BATCH_INIT = re.compile(r'PoolBatch: (count|group) adjacent decommits at 0x004026F2 under the 0x00402770 pool lock')
BATCH = re.compile(
    r'PoolBatch: (plan|issue) (\d+) pages, (\d+) single (\d+) grouped (\d+) calls '
    r'(\d+) refused (\d+) retries (\d+) failed')


def batching(lines):
    """Distinguish predicted call counts from actual batched decommits."""
    target = ''
    pages = single = groups = calls = 0
    for line in lines:
        if not line.startswith('PoolBatch:'):
            continue
        if start := BATCH_INIT.fullmatch(line):
            if target:
                raise ValueError('repeated PoolBatch installation')
            target = 'plan' if start[1] == 'count' else 'issue'
            continue
        event = BATCH.fullmatch(line)
        if not event or event[1] != target:
            raise ValueError(f'unknown or inconsistent PoolBatch line {line}')
        count, singles, ranges, sent, refused, retries, failed = map(int, event.groups()[1:])
        if refused or retries or failed:
            raise ValueError(f'not a clean batch measurement {line}')
        if (not sent or sent != singles + ranges or count < singles + 2 * ranges or
                (not ranges and count != singles)):
            raise ValueError(f'page and call counters disagree {line}')
        pages += count
        single += singles
        groups += ranges
        calls += sent
    if target and not calls:
        raise ValueError('no measured PoolBatch calls')
    if target:
        return dict(mode=target, pages=pages, single=single, groups=groups, calls=calls)


def show(run, desktop):
    rate, rows, marks, _ = frames.read_run(run, desktop, '1280x800')
    log = (run / 'plugin-logs/OBNG.log').read_text(errors='replace')
    mode, s, peaks = totals(log.splitlines())
    if batch := batching(log.splitlines()):
        print(run.name, 'PoolBatch', batch)
    print(run.name, 'mode', mode, {k: round(v, 3) for k, v in s.items()})
    print('sort mean %.3f ms, release mean %.3f ms, peak per reporting window' %
          (s['sort_ms']/s['sorts'], s['release_ms']/s['runs']))
    ends = [row.end for row in rows]
    for ms, tick, before, after in sorted(peaks, reverse=True):
        label, start = max(((key, t) for key, t in marks.items() if t <= tick),
                           default=('startup', tick), key=lambda pair: pair[1])
        i = bisect.bisect_right(ends, tick)
        info = 'outside frame capture'
        if 0 < i < len(ends):
            a, b = rows[i-1:i+1]
            info = 'interval %.3f ms menu %d/%d' % ((b.end-a.end)*1000/rate, a.menu, b.menu)
        print('%s%s %.3f ms, committed %.2f -> %.2f MiB' %
              (label, f'+{(tick-start)/rate:.2f}s' if label != 'startup' else '', ms,
               before/2**20, after/2**20), info)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    args = parser.parse_args()
    show(args.run, args.allow_missing_eyes)
