#!/usr/bin/env python3
"""Check an exclusive three-way shader package trial against the game and unchanged OBNG."""

import argparse
from pathlib import Path
import re
import statistics

import controls
import frames
import pose
import stereo


def packages(summary, checksums):
    """Match the post-run sha256sum list to the sole declared Data override."""
    links = re.findall(r'^- Data: (.*)$', summary, re.M)
    if len(links) != 1:
        raise ValueError('expected only a shader folder override')
    link = re.fullmatch(r"the slot's Shaders linked to (.+), not the player's", links[0])
    if not link or not Path(link[1]).is_absolute():
        raise ValueError('unknown shader folder')
    result = {}
    for line in checksums.splitlines():
        match = re.fullmatch(r'([a-f0-9]{64})  (.+)', line)
        if not match or Path(match[2]).parent != Path(link[1]):
            raise ValueError('bad checksum or wrong shader directory')
        name = Path(match[2]).name.lower()
        if not re.fullmatch(r'shaderpackage\d{3}\.sdp', name) or name in result:
            raise ValueError('unexpected or duplicate shader package')
        result[name] = match[1]
    if set(result) != {f'shaderpackage{n:03}.sdp' for n in range(1, 20)}:
        raise ValueError('expected all 19 package hashes')
    return result


def validate(rows, inventory, target):
    if len(rows) not in (3, 6) or len(inventory) != len(rows):
        raise ValueError('expected A B C or A B C C B A')
    if len(rows) == 6 and (rows != rows[::-1] or inventory != inventory[::-1]):
        raise ValueError('reverse series differs')
    controls.validate(rows[:2])
    if not rows[1][0] or not rows[1][1] or rows[1] != rows[2]:
        raise ValueError('need identical OBNG, INI and controls for B and C')
    a, b, c = inventory[:3]
    if a != b or a.keys() != c.keys():
        raise ValueError('different stock shaders or incomplete package sets')
    if {key for key in a if a[key] != c[key]} != {target}:
        raise ValueError('expected only the named package to change')
    return a[target], c[target]


def measurements(path, log, desktop, window):
    if desktop:
        rate, rows, marks, _ = frames.read_run(path, True, '1280x800')
        start, stop = window.split(':')
        _, pairs = frames.select(rows, marks, start, stop, 3 * rate, None)
        if any(marks[start] < t < marks[stop] for t in marks.values()):
            raise ValueError('intervening mark')
        expected = sum(marks[start] + 3 * rate <= row.end <= marks[stop] for row in rows) - 1
        if not pairs or len(pairs) != expected:
            raise ValueError('missing or interrupted desktop window')
        return [(b.end - a.end) * 1000 / rate for a, b in pairs], None
    _, hz = stereo.headset((path / 'summary.md').read_text(), log)
    if hz != 90:
        raise ValueError('expected 90 Hz')
    capture = stereo.read_capture(path)
    count, samples, _ = stereo.measure_windows(capture, log, [window], 3, None)
    if count != 2:
        raise ValueError('expected dual rendering')
    return samples['interval'], samples['scene_pass.gpu']


def report(runs, target, same_patches):
    if len({p.name for p in runs}) != len(runs) or len({p.resolve() for p in runs}) != len(runs):
        raise ValueError('reused a run')
    rows, inventory, views = [], [], []
    for path in runs:
        summary = (path / 'summary.md').read_text()
        inventory.append(packages(summary, (path.parent.parent / 'shaders.sha256').read_text()))
        rows.append(controls.read(path, True, None))
        views.extend(pose.captures((path / 'OBVR.log').read_text(errors='replace')))
    print('Package SHA-256, A/B and C', *validate(rows, inventory, target))
    pose.compare(views, same_patches=same_patches)
    print('Camera matched, grass patches', [v.patches for v in views])
    desktop = 'Render.Enabled=0 ' in rows[0][2].mode
    pooled = {arm: ([], []) for arm in 'ABC'}
    for arm, path in zip('ABCCBA', runs):
        values, gpu = measurements(path, (path / 'OBVR.log').read_text(errors='replace'), desktop, 'forest:finish')
        pooled[arm][0].extend(values)
        pooled[arm][1].extend(gpu or [])
        show(arm + ' ' + path.name, values, gpu, desktop)
    if len(runs) == 6:
        for arm, (values, gpu) in pooled.items():
            show(arm + ' pooled', values, gpu, desktop)


def show(label, values, gpu, desktop):
    print(label, f'{1000 / statistics.fmean(values):.3f} FPS', stereo.stats(values, 60 if desktop else 90))
    if gpu:
        print('  both GPU scene passes', stereo.stats(gpu, 90))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+', type=Path)
    parser.add_argument('--package', default='shaderpackage017.sdp')
    parser.add_argument('--same-patches', action='store_true')
    args = parser.parse_args()
    try:
        report(args.runs, args.package.lower(), args.same_patches)
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
