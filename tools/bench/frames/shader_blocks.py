#!/usr/bin/env python3
"""Compare guarded shader substitutions inside one loaded forest, separately from uninstrumented runs."""

import argparse
from pathlib import Path
import re
import statistics

import controls
import frames
import pose
import shader_trials
import stereo

ORDER = (0, 1, 3, 2, 1, 2, 0, 3, 2, 3, 1, 0, 3, 0, 2, 1)
NAMES = ('stock', 'grass', 'leaves', 'both')
RECORD = re.compile(r'^FoliageCycle: (\d+) (\d+) (\d+) (\d+) grass (\d+) leaf (\d+) refused (\d+) errors (\d+)$', re.M)


def blocks(text, rate, marks):
    """Select two complete cycles after the screenshot guard, aligned to a group of four."""
    rows = [tuple(map(int, row)) for row in RECORD.findall(text)]
    if not rows or len(rows) != text.count('FoliageCycle:') or rate < 2:
        raise ValueError('bad cycle log or frequency')
    period = rate // 2
    start = next((i for i, row in enumerate(rows) if row[2] >= marks['forest'] + 3*rate and row[0] % 4 == 0),
                 len(rows))
    steps = rows[start:start+32]
    if len(steps) != 32 or steps[-1][3] > marks['finish']:
        raise ValueError('expected two full cycles')
    for i, (n, arm, lo, hi, grass, leaf, refused, err) in enumerate(steps):
        if n != steps[0][0]+i or arm != ORDER[n % 16] or (i and steps[i-1][3] != lo):
            raise ValueError('cycle order or continuity')
        if lo // period != n or hi // period != n+1 or not .35*rate <= hi-lo <= .65*rate:
            raise ValueError('cycle timing')
        if min(grass, leaf) <= 0 or refused or err:
            raise ValueError('unexpected shader state, missing hits or device error')
        yield arm, lo + round(rate*.125), hi - round(rate*.025)


def capture(slot):
    log = (slot / 'OBVR.log').read_text(errors='replace')
    proof = (slot / 'plugin-logs/OBNG.log').read_text(errors='replace')
    dll, ini, config = controls.read(slot, True, None)
    if not dll or not ini:
        raise ValueError('missing probe')
    desktop = 'Render.Enabled=0 ' in config.mode
    summary = (slot / 'summary.md').read_text()
    hashes = shader_trials.packages(summary, (slot.parent.parent / 'shaders.sha256').read_text())
    if hashes['shaderpackage017.sdp'] != '50d24b5b63d6b7b7b0381c4eebd8da11b467f38201dbf88d504fa8cc8e3e72cc':
        raise ValueError('expected the stock package')
    views = pose.captures(log)
    pose.compare(views, same_patches=True)
    print(slot.name, dll, ini.digest, config.power, *views)
    if desktop:
        rate, rows, marks, _ = frames.read_run(slot, True, '1280x800')
    else:
        _, hz = stereo.headset(summary, log)
        if hz != 90:
            raise ValueError('expected 90 Hz')
        meta, cpu, rows, device = stereo.read_capture(slot)
        rate = meta['qpc_frequency']
        marks = {name: int(t) for name, t in controls.MARK.findall(log)}
    data = []
    for arm, lo, hi in blocks(proof, rate, marks):
        if desktop:
            _, pairs = frames.select(rows, {'a': lo, 'b': hi}, 'a', 'b', 0, None)
            if not pairs or len(pairs) != sum(lo <= v.end <= hi for v in rows)-1:
                raise ValueError('missing desktop pairs')
            sample = [(b.end-a.end)*1000/rate for a, b in pairs]
            gpu = []
        else:
            count, values = stereo.analyze(cpu, rows, device, rate, lo, hi)
            if count != 2:
                raise ValueError('expected dual rendering')
            sample = values['interval']
            gpu = values['scene_pass.gpu']
        data.append((arm, sample, gpu))
    return data


def differences(groups, arm):
    """Compare equal-weight block means against stock in the same four-block group."""
    if len(groups) != 8 or any(set(g) != set(range(4)) for g in groups):
        raise ValueError('incomplete groups')
    return [g[arm] - g[0] for g in groups]


def report(data):
    for index in ([1, 2] if data[0][2] else [1]):
        print('Intervals' if index == 1 else 'Both GPU scene passes')
        groups = [{r[0]: statistics.fmean(r[index]) for r in data[i:i+4]} for i in range(0, len(data), 4)]
        for arm, name in enumerate(NAMES):
            pooled = [v for row in data if row[0] == arm for v in row[index]]
            delta = differences(groups, arm)
            print(name, stereo.stats(pooled, 90 if data[0][2] else 60),
                  f'paired mean delta {statistics.fmean(delta):+.3f} ms, faster in {sum(v < 0 for v in delta)}/8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slot', type=Path)
    args = parser.parse_args()
    try:
        report(capture(args.slot))
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
