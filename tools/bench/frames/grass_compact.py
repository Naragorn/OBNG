#!/usr/bin/env python3
"""Check packed grass coverage, draw accounting and exclusive A B C timings."""

import argparse
from pathlib import Path
import re

import grass_trim

FIELDS = ('draws triangles changed removed skipped writes live issued complete checked '
          'before after alpha mismatch pairs native pixels different painted errors').split()
ROW = re.compile(' '.join(rf'{key} ([0-9]+)' for key in FIELDS))


def preset(base, mode):
    if (mode not in (1, 2) or base.count(b'[Route]\n') != 1 or base.count(b'\nGrassTrim=2\n') != 1 or
            re.search(rb'(?im)^\s*(GrassCompact|GrassEarlyAlpha)\s*=', base)):
        raise ValueError('need trimmed baseline with neither grass experiment')
    route = f'[Route]\nGrassCompact={mode}\n'.encode()
    return grass_trim.digest(base.replace(b'[Route]\n', route))


def validate(row, proof):
    if row['errors'] or row['different'] or row['mismatch']:
        raise ValueError('device failure, changed pixels or coverage disagreement')
    if not (row['draws'] >= row['changed'] >= row['skipped'] and
            row['triangles'] >= row['removed'] >= row['checked'] and
            row['removed'] >= 10 * row['changed'] and row['triangles'] >= 10 * row['draws']):
        raise ValueError('inconsistent draw or triangle counters')
    if proof:
        if (row['live'] or not 0 <= row['issued'] - row['complete'] <= 32 or
                row['issued'] != (row['draws'] + 126) // 127 or
                not row['before'] >= row['after'] >= row['alpha'] or
                not row['changed'] >= row['pairs'] >= row['native'] or
                row['pixels'] < row['painted']):
            raise ValueError('invalid coverage or replay accounting')
    elif row['live'] + row['skipped'] != row['changed'] or any(row[k] for k in FIELDS[7:]):
        raise ValueError('missed submission or probe work in timed run')


CACHE = re.compile(r'GrassCompactCache: lookups ([0-9]+) hits ([0-9]+) checked ([0-9]+)')


def cache_counts(log, proof):
    prev = None
    for line in log.splitlines():
        if not line.startswith('GrassCompactCache:'):
            continue
        result = CACHE.fullmatch(line)
        if not result:
            raise ValueError('bad grass cache summary')
        calls, hits, checks = row = tuple(map(int, result.groups()))
        if hits > calls or checks != (hits if proof else 0):
            raise ValueError('unverified hits or comparison in timed run')
        if prev is not None and any(x < y for x, y in zip(row, prev)):
            raise ValueError('decreasing cache counters')
        prev = row
    if not prev or not prev[1]:
        raise ValueError('no recorded cache hit')
    return prev


def counts(log, proof):
    trim = grass_trim.counts(log, False)
    lines = [s.removeprefix('GrassCompact: ') for s in log.splitlines() if s.startswith('GrassCompact: ')]
    mode = 'compare' if proof else 'pack'
    if 'GrassEarlyAlpha:' in log or len(lines) < 2 or lines[0] != mode + ', repeated stock groups only':
        raise ValueError('missing or wrong GrassCompact mode')
    prev = dict.fromkeys(FIELDS, 0)
    for line in lines[1:]:
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError('bad GrassCompact summary')
        row = dict(zip(FIELDS, map(int, match.groups()), strict=True))
        if any(row[k] < prev[k] for k in FIELDS):
            raise ValueError('decreasing counters')
        validate(row, proof)
        prev = row
    if not prev['removed'] or not prev['writes'] or not prev['changed']:
        raise ValueError('no shortened submission with shifted groups')
    if (prev['draws'] > trim['accepted'] - trim['empty'] or
            prev['triangles'] > trim['triangles'] - trim['saved']):
        raise ValueError('packing count exceeds the trimmed input')
    if proof and (not all(prev[k] for k in ('complete', 'checked', 'alpha', 'native', 'painted')) or
                  prev['before'] == prev['after']):
        raise ValueError('missing positive control for coverage or HDR')
    if 'GrassCompactCache:' in log:
        calls, hits, checks = cache_counts(log, proof)
        if calls < prev['draws'] or calls > trim['accepted']:
            raise ValueError('inconsistent grass cache lookups')
        prev.update(lookups=calls, hits=hits, checks=checks)
    return prev


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_ini', type=Path)
    parser.add_argument('proof', type=Path)
    parser.add_argument('runs', nargs='+', type=Path)
    parser.add_argument('--allow-patch-variation', action='store_true')
    args = parser.parse_args()
    try:
        grass_trim.check(args.runs, args.proof, args.base_ini.read_bytes(), args.allow_patch_variation,
                         fingerprint=preset, evidence=counts, require_desktop_angles=True)
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
