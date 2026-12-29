#!/usr/bin/env python3
"""Check stock grass rejection proofs and exclusive A B C or A B C C B A timings."""

import argparse
from dataclasses import replace
import hashlib
from pathlib import Path
import re

import controls
import pose
import shader_trials as trial

KEYS = ('draws programs streams accepted changed empty triangles saved '
        'queries complete tested samples raw errors').split()
ROW = re.compile(' '.join(rf'{key} ([0-9]+)' for key in KEYS))
STOCK = '50d24b5b63d6b7b7b0381c4eebd8da11b467f38201dbf88d504fa8cc8e3e72cc'


def counts(log, proof):
    lines = [s.removeprefix('GrassTrim: ') for s in log.splitlines() if s.startswith('GrassTrim: ')]
    mode = 'compare' if proof else 'trim'
    if len(lines) < 2 or lines[0] != mode + ', stock GRASS2030/2004 only':
        raise ValueError('missing or wrong GrassTrim mode')
    previous = dict.fromkeys(KEYS, 0)
    for line in lines[1:]:
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError('bad GrassTrim summary')
        c = dict(zip(KEYS, map(int, match.groups()), strict=True))
        if any(c[k] < previous[k] for k in KEYS) or any(c[a] < c[b] for a, b in zip(KEYS[:5], KEYS[1:6])):
            raise ValueError('decreasing or inconsistent counts')
        if c['errors'] or c['samples'] or not c['triangles'] >= c['saved'] >= c['tested']:
            raise ValueError('query failure, visible sample or bad triangle count')
        if proof:
            if c['changed'] != c['queries'] or not 0 <= c['queries'] - c['complete'] <= 512:
                raise ValueError('unaccounted rejection')
            if c['queries'] == c['complete'] and c['saved'] != c['tested']:
                raise ValueError('completed queries do not cover the claimed triangles')
        elif any(c[k] for k in KEYS[8:]):
            raise ValueError('proof work in timed run')
        previous = c
    if not previous['saved'] or not previous['changed']:
        raise ValueError('no reduction')
    if proof and not all(previous[k] for k in ('complete', 'tested', 'raw')):
        raise ValueError('no completed positive control')
    return previous


def digest(data):
    return hashlib.sha256(data).hexdigest()[:16]


def preset(base, mode):
    if base.count(b'[Route]\n') != 1 or b'grasstrim' in base.lower():
        raise ValueError('expected one Route section and no prior GrassTrim setting')
    return digest(base.replace(b'[Route]\n', f'[Route]\nGrassTrim={mode}\n'.encode()))


def check(runs, proof, base, allow_variation, *, fingerprint=preset, evidence=counts,
          require_desktop_angles=False):
    if len(runs) not in (3, 6) or len({p.name for p in [proof, *runs]}) != len(runs) + 1:
        raise ValueError('expected distinct proof and A B C or A B C C B A slots')
    result, views, inventory, stats, proof_views = [], [], [], [], []
    for arm, path in zip('PABCCBA', [proof, *runs]):
        log = (path / 'OBVR.log').read_text(errors='replace')
        inventory.append(trial.packages((path / 'summary.md').read_text(),
                                        (path.parent.parent / 'shaders.sha256').read_text()))
        dll, ini, settings = controls.read(path, True, None)
        if arm != 'A':
            mode = {'B': 0, 'C': 2, 'P': 1}[arm]
            expected = fingerprint(base, mode) if mode else digest(base)
            if not ini or ini.overrides or ini.digest != expected:
                raise ValueError('wrong OBNG settings')
            ini = replace(ini, digest=digest(base))
            if mode:
                text = (path / 'plugin-logs/OBNG.log').read_text(errors='replace')
                stats.append((path.name, evidence(text, arm == 'P')))
        result.append((dll, ini, settings))
        endpoints = pose.captures(log, require_desktop_angles=require_desktop_angles)
        pose.compare(endpoints, same_patches=True)
        (proof_views if arm == 'P' else views).extend(endpoints)
    if inventory[0]['shaderpackage017.sdp'] != STOCK or any(x != inventory[0] for x in inventory):
        raise ValueError('shader packages differ')
    if result[0] != result[3]:
        raise ValueError('proof and timed C controls or DLL differ')
    controls.validate(result[1:])
    pose.compare(proof_views + views)
    pose.compare(views, same_patches=not allow_variation)
    print('Grass patches in timed slots', [v.patches for v in views[::2]])
    for name, row in stats:
        print(name, row)
    desktop = 'Render.Enabled=0 ' in result[0][2].mode
    pooled = {arm: ([], []) for arm in 'ABC'}
    for arm, path in zip('ABCCBA', runs):
        log = (path / 'OBVR.log').read_text(errors='replace')
        values, gpu = trial.measurements(path, log, desktop, 'forest:finish')
        trial.show(arm + ' ' + path.name, values, gpu, desktop)
        pooled[arm][0].extend(values)
        pooled[arm][1].extend(gpu or [])
    if len(runs) == 6:
        for arm, (values, gpu) in pooled.items():
            trial.show(arm + ' pooled', values, gpu, desktop)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_ini', type=Path)
    parser.add_argument('proof', type=Path)
    parser.add_argument('runs', nargs='+', type=Path)
    parser.add_argument('--allow-patch-variation', action='store_true')
    args = parser.parse_args()
    try:
        check(args.runs, args.proof, args.base_ini.read_bytes(), args.allow_patch_variation)
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
