#!/usr/bin/env python3
"""Validate a continuous Kvatch to Anvil flight in exclusive mirrored slots."""

import argparse
import csv
from dataclasses import replace
import hashlib
import math
from pathlib import Path
import re
import statistics
import sys

import controls
import frames
import grass_trim
import shader_trials
import stereo


def course(log):
    """The harness gives the actual camera direction and position at each endpoint."""
    points = {}
    key = None
    for line in log.splitlines():
        if mark := controls.MARK.match(line):
            key = mark[1]
            if key in points:
                raise ValueError('duplicate mark')
            points[key] = {'tick': int(mark[2])}
        if key not in ('ride', 'finish'):
            continue
        for field, regex in (
            ('feet', r'RoomFollow: at the mark - following, the feet at (.+?),'),
            ('angle', r'Free aim: at the mark - off; the view turned (\S+) tilted (.+?),'),
        ):
            if match := re.match(regex, line):
                if field in points[key]:
                    raise ValueError('duplicate ' + field)
                points[key][field] = tuple(map(float, ' '.join(match.groups()).split()))
    start, end = points['ride'], points['finish']
    seconds = (end['tick'] - start['tick']) / 1e7
    if not 59.8 <= seconds <= 60.2:
        raise ValueError('unexpected trip duration')
    for point, expected, tolerance in ((start, (-135042, -12592, 11114), 0.3),
                                       (end, (-166600, -19300, 11114), 128)):
        if point['angle'] != (102, 0):
            raise ValueError('camera turned')
        if not all(abs(x-y) <= tolerance for x, y in zip(point['feet'], expected, strict=True)):
            raise ValueError('position outside the course')
    if abs(end['feet'][2] - start['feet'][2]) > 0.3:
        raise ValueError('changed elevation')
    if abs((end['feet'][1]-start['feet'][1]) - (end['feet'][0]-start['feet'][0])*math.tan(math.radians(12))) > 5:
        raise ValueError('off axis')
    return end['feet']


def inventory(path):
    raw = (path.parent.parent / 'shaders.sha256').read_text()
    # sha256sum ran from the root of this worktree.
    root = Path(__file__).resolve().parents[3]
    checks = re.sub(r'(?m)^([a-f0-9]{64}  )([^/].+)$', lambda m: m[1]+str(root / m[2]), raw)
    return shader_trials.packages((path/'summary.md').read_text(), checks)


def samples(path, log, desktop):
    if desktop:
        hz, rows, marks, _ = frames.read_run(path, True, '1280x800')
        lo, hi = marks['ride'] + hz, marks['ride'] + 55 * hz
        _, pairs = frames.select(rows, {'lo': lo, 'hi': hi}, 'lo', 'hi', 0, None)
        expected = sum(lo <= row.end <= hi for row in rows) - 1
        if not pairs or len(pairs) != expected or hz != 10_000_000:
            raise ValueError('incomplete desktop trace or menu during trip')
        return [(b.end-a.end) * 1000 / hz for a, b in pairs], []
    if stereo.headset((path/'summary.md').read_text(), log)[1] != 90:
        raise ValueError('unexpected headset frequency')
    capture = stereo.read_capture(path)
    count, data, _ = stereo.measure_windows(capture, log, ['ride:finish'], 1, 54)
    if count != 2:
        raise ValueError('missing stereo pass')
    return data['interval'], data['scene_pass.gpu']


def metrics(data):
    if not data:
        return ['-']*5
    ordered = sorted(data)
    if not all(math.isfinite(x) and x > 0 for x in ordered):
        raise ValueError('invalid duration')
    return [len(data)] + [f'{v:.3f}' for v in (statistics.fmean(data), ordered[math.ceil(.95*len(data))-1],
                                              ordered[math.ceil(.99*len(data))-1], ordered[-1])]


def check(paths, base, candidate, evidence, *, observe=None):
    if len(paths) not in (3, 6) or len({p.name for p in paths}) != len(paths):
        raise ValueError('expected distinct A B C or A B C C B A runs')
    configs, output, endpoints = [], [], []
    pooled = {arm: ([], []) for arm in 'ABC'}
    for arm, path in zip('ABCCBA', paths):
        log = (path/'OBVR.log').read_text(errors='replace')
        dll, ini, settings = controls.read(path, True, None)
        desktop = 'Render.Enabled=0 ' in settings.mode
        script = 'obng-terrain-flat.txt' if desktop else 'obng-terrain-vr.txt'
        expected = Path(__file__).resolve().parents[2] / 'hand-scripts' / script
        if settings.script != hashlib.sha256(expected.read_bytes()).hexdigest() or settings.power != 15000000:
            raise ValueError('different course or power cap')
        if arm == 'A':
            stock = inventory(path)
        if stock['shaderpackage017.sdp'] != grass_trim.STOCK or inventory(path) != stock:
            raise ValueError('changed shader inventory')
        endpoints.append(course(log))
        if arm != 'A':
            if not ini or ini.overrides or ini.digest != grass_trim.digest(base if arm == 'B' else candidate):
                raise ValueError('unexpected preset')
            if arm == 'C':
                evidence((path/'plugin-logs/OBNG.log').read_text(errors='replace'))
                ini = replace(ini, digest=grass_trim.digest(base))
        configs.append((dll, ini, settings))
        frame, gpu = samples(path, log, desktop)
        if observe:
            observe(path, log, desktop, frame)
        pooled[arm][0].extend(frame)
        pooled[arm][1].extend(gpu)
        output.append([path.name, arm, dll or '-', *endpoints[-1], f'{1000/statistics.fmean(frame):.3f}',
                       *metrics(frame), *metrics(gpu)])
    controls.validate(configs)
    if max(x for x, _, _ in endpoints) - min(x for x, _, _ in endpoints) > 128:
        raise ValueError('trips diverged by more than 128 units')
    return output, pooled

KEYS = ('draws accepted changed empty saved blocks rejected pairs native painted pixels different errors').split()


def counts(log, proof=False):
    lines = [line for line in log.splitlines() if line.startswith('TerrainLayer: ')]
    mode = 1 if proof else 2
    if len(lines) < 2 or lines[0] != f'TerrainLayer: mode {mode}':
        raise ValueError('missing or wrong mode')
    previous = dict.fromkeys(KEYS, 0)
    for line in lines[1:]:
        fields = line.split()[1:]
        if fields[::2] != KEYS or not all(n.isdecimal() for n in fields[1::2]):
            raise ValueError('unknown terrain summary')
        c = dict(zip(KEYS, map(int, fields[1::2]), strict=True))
        if any(c[k] < previous[k] for k in KEYS):
            raise ValueError('counter reset')
        if not c['draws'] >= c['accepted'] >= c['changed'] >= c['empty']:
            raise ValueError('bad draw count')
        if not 511*c['empty'] + c['changed'] <= c['saved'] <= 511*c['changed'] + c['empty']:
            raise ValueError('bad triangle count')
        if c['different'] or c['errors'] or c['painted'] > c['pixels']:
            raise ValueError('failure or pixel mismatch')
        if c['native'] > c['pairs'] or c['pairs'] > min(96, c['changed']):
            raise ValueError('invalid comparison count')
        if not proof and any(c[k] for k in KEYS[7:]):
            raise ValueError('readback during timing')
        previous = c
    if not previous['saved'] or not previous['blocks']:
        raise ValueError('no filtered draws')
    if proof and not all(previous[k] for k in ('pairs', 'native', 'painted')):
        raise ValueError('missing positive control')
    return previous


def preset(base):
    if base.count(b'[Route]\n') != 1 or b'terrainlayer' in base.lower():
        raise ValueError('expected one Route section and no prior TerrainLayer setting')
    return base.replace(b'[Route]\n', b'[Route]\nTerrainLayer=2\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', required=True, type=Path, help='previous OBNG preset')
    parser.add_argument('runs', nargs='+', type=Path, help='A B C or A B C C B A slot folders')
    args = parser.parse_args()
    base = args.base.read_bytes()
    output, pooled = check(args.runs, base, preset(base), counts)
    writer = csv.writer(sys.stdout, lineterminator='\n')
    fields = ['n', 'mean', 'p95', 'p99', 'worst']
    writer.writerow(['run', 'arm', 'dll', 'x', 'y', 'z', 'fps'] +
                    [kind+'_'+field for kind in ('frame', 'gpu') for field in fields])
    writer.writerows(output)
    for arm, (frame, gpu) in pooled.items():
        writer.writerow(['pooled', arm, '', '', '', '', f'{1000/statistics.fmean(frame):.3f}',
                         *metrics(frame), *metrics(gpu)])


if __name__ == '__main__':
    main()
