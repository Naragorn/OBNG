#!/usr/bin/env python3
"""Check early alpha and terminal draw rejection in an exclusive forest trial."""

import argparse
from functools import partial
from pathlib import Path
import re

import grass_trim

FIELDS = 'eligible drawn shaders errors pairs native pixels different nonuniform'.split()
ROW = re.compile(' '.join(rf'{field} ([0-9]+)' for field in FIELDS))
CHECK = re.compile(r'DrawReject: checked ([0-9]+), mismatches ([0-9]+), repeated ([0-9]+)')


def preset(base, mode, *, draw_only=False):
    if (base.count(b'[Route]\n') != 1 or base.count(b'\nGrassTrim=2\n') != 1 or
            re.search(rb'(?im)^\s*(GrassEarlyAlpha|DrawReject)\s*=', base) or mode not in (1, 2)):
        raise ValueError('need trimmed baseline without early alpha or draw rejection overrides')
    # Both series use the same differential run. Only the timed INI changes.
    settings = f'[Route]\nDrawReject={mode}\n'.encode()
    if not draw_only or mode == 1:
        settings += f'GrassEarlyAlpha={mode}\n'.encode()
    return grass_trim.digest(base.replace(b'[Route]\n', settings))


def predictions(lines, proof):
    rows = [s for s in lines if s.startswith('DrawReject: checked')]
    prev = (0, 0)
    for row in rows:
        hit = CHECK.fullmatch(row)
        if not proof or not hit:
            raise ValueError('unexpected or malformed prediction check')
        checked, errors, hits = map(int, hit.groups())
        if errors or not prev[1] <= hits <= checked or checked < prev[0]:
            raise ValueError('prediction mismatch or inconsistent counters')
        prev = checked, hits
    if proof and not prev[1]:
        raise ValueError('no repeated predictions checked')
    return prev


def alpha(lines, proof):
    rows = [s.removeprefix('GrassEarlyAlpha: ') for s in lines if s.startswith('GrassEarlyAlpha: ')]
    mode = 'compare' if proof else 'discard'
    if len(rows) < 2 or rows[0] != mode + ', stock GRASS2004 only':
        raise ValueError('missing or wrong alpha mode')
    prev = dict.fromkeys(FIELDS, 0)
    for row in rows[1:]:
        match = ROW.fullmatch(row)
        if not match:
            raise ValueError('bad alpha summary')
        c = dict(zip(FIELDS, map(int, match.groups()), strict=True))
        if any(c[k] < prev[k] for k in FIELDS) or c['errors'] or c['different']:
            raise ValueError('decreasing counters, device failure or changed pixels')
        if proof:
            if (c['drawn'] or not c['eligible'] >= c['pairs'] >= c['native'] or
                    c['nonuniform'] > c['pixels'] or c['pixels'] < c['pairs']):
                raise ValueError('invalid comparison counters')
        elif c['drawn'] != c['eligible'] or any(c[k] for k in FIELDS[4:]):
            raise ValueError('missed submission or probe work in timed run')
        prev = c
    if not prev['shaders'] or not prev['eligible'] or (proof and not (prev['native'] and prev['nonuniform'])):
        raise ValueError('no shader, matched draw or positive control')
    return prev


def evidence(log, proof, *, draw_only=False):
    trim = grass_trim.counts(log, False)
    lines = log.splitlines()
    if draw_only and not proof:
        predictions(lines, False)
        if 'GrassEarlyAlpha:' in log:
            raise ValueError('unexpected shader route in submission-only trial')
        return trim
    result = alpha(lines, proof)
    if result['eligible'] > trim['accepted'] - trim['empty']:
        raise ValueError('more shader draws than surviving grass ranges')
    result['checked'], result['repeated'] = predictions(lines, proof)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_ini', type=Path)
    parser.add_argument('proof', type=Path)
    parser.add_argument('runs', nargs='+', type=Path)
    parser.add_argument('--allow-patch-variation', action='store_true')
    parser.add_argument('--draw-only', action='store_true',
                        help='compare DrawReject alone using the same combined proof')
    args = parser.parse_args()
    try:
        grass_trim.check(args.runs, args.proof, args.base_ini.read_bytes(), args.allow_patch_variation,
                         fingerprint=partial(preset, draw_only=args.draw_only),
                         evidence=partial(evidence, draw_only=args.draw_only))
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
