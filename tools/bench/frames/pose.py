#!/usr/bin/env python3
"""Check the reported pose at both ends of several forest measurements."""

import argparse
from dataclasses import dataclass
from pathlib import Path
import math
import re

MARK = re.compile(r'^HandScript: mark (\S+) ')
FEET = re.compile(r'^RoomFollow: at the mark - not following, the feet at ([^,]+),')
EYE = re.compile(r'^Camera: at the mark - the eyes at (.+?) look along (.+?) \(')
GRASS = re.compile(r'^Grass: at the mark - .*?(\d+) patches under the Grass node')
STANDING = re.compile(r"^Camera: at the mark the view's eye stands (\S+) units over the feet")
ANGLES = re.compile(r'^Free aim: at the mark - off; the view turned (\S+) tilted ([^,]+),')
FLAGS = re.compile(r'^Config: Render\.Enabled=([01]) ')


def coords(text, n=3):
    fields = tuple(map(float, text.split()))
    if len(fields) != n or not all(math.isfinite(x) for x in fields):
        raise ValueError(f'bad position or direction {text}')
    return fields


@dataclass
class Pose:
    feet: tuple
    patches: int
    eye: tuple
    direction: tuple


def captures(log, *, require_desktop_angles=False):
    states = {}
    current = None
    vr = None
    readings = [('feet', FEET), ('vr', EYE), ('grass', GRASS), ('standing', STANDING)]
    if require_desktop_angles:
        readings.append(('angles', ANGLES))
    for line in log.splitlines():
        if mode := FLAGS.match(line):
            if vr is not None and vr != (mode[1] == '1'):
                raise ValueError('render mode changed')
            vr = mode[1] == '1'
        if flag := MARK.match(line):
            name = flag[1]
            current = None
            if name in ('forest', 'finish'):
                if name in states:
                    raise ValueError(f'two marks named {name}')
                current = states[name] = {}
        if current is None:
            continue
        for key, pattern in readings:
            if part := pattern.match(line):
                if key in current:
                    raise ValueError(f'duplicate {key} reading')
                current[key] = part.groups()
    if vr is None or list(states) != ['forest', 'finish']:
        raise ValueError('missing mode or measurement marks')
    result = []
    for name, state in states.items():
        try:
            feet, patches = coords(state['feet'][0]), int(state['grass'][0])
            if not patches:
                raise ValueError(f'no grass at {name}')
            if vr:
                eye, direction = map(coords, state['vr'])
            else:
                eye = coords(state['standing'][0], 1)
                direction = coords(' '.join(state['angles']), 2) if require_desktop_angles else ()
            result.append(Pose(feet, patches, eye, direction))
        except KeyError as e:
            raise ValueError(f'missing reading at {name}: {e}') from e
    return result


def compare(poses, tolerance=0.2, *, same_patches=False):
    if not poses or not math.isfinite(tolerance) or tolerance < 0:
        raise ValueError('no observations or invalid tolerance')
    if same_patches:
        patches = sorted({row.patches for row in poses})
        if len(patches) != 1:
            raise ValueError(f'grass patch counts differ: {patches}')
    for key in ('feet', 'eye', 'direction'):
        values = [getattr(row, key) for row in poses]
        limit = 0 if key == 'direction' else tolerance
        for i, group in enumerate(zip(*values, strict=True)):
            if max(group) - min(group) > limit + 1e-8:
                raise ValueError(f'{key} axis {i} differs: {min(group)} .. {max(group)}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', type=Path, nargs='+')
    parser.add_argument('--tolerance', type=float, default=0.2)
    parser.add_argument('--same-patches', action='store_true',
                        help='require one grass patch count across every forest and finish mark')
    args = parser.parse_args()
    readings = []
    for run in args.runs:
        samples = captures((run / 'OBVR.log').read_text(errors='replace'))
        print(run.name, *samples)
        readings.extend(samples)
    compare(readings, args.tolerance, same_patches=args.same_patches)
