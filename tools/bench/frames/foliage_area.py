#!/usr/bin/env python3
"""Check per-draw occlusion samples for two stock foliage programs in an exclusive forest slot."""

import argparse
from collections import Counter
from pathlib import Path
import re

import controls
import frames
import pose
import shader_trials
import stereo


KEYS = ('hits', 'chosen', 'refused', 'ready', 'bad', 'empty', 'masked', 'covered', 'mixed',
        'primitives', 'zero_primitives', 'raw', 'alpha', 'depth', 'both', 'live', 'zero_area')
ROW = re.compile(r'^FoliageArea: (\d+) (\d+) ([01]) hits (\d+) chosen (\d+) refused (\d+) ready (\d+) bad (\d+) '
                 r'zero (\d+) (\d+) (\d+) (\d+) primitives (\d+) (\d+) area (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$', re.M)
PART_KEYS = ('lists', 'strips', 'parents', 'shortened', 'runs', 'split_area',
             'extra_area', 'split_primitives', 'extra_primitives')
PART = re.compile(r'^FoliageParts: (\d+) (\d+) ([01]) lists (\d+) strips (\d+) parents (\d+) shortened (\d+) '
                  r'runs (\d+) area (\d+) (\d+) primitives (\d+) (\d+)$', re.M)
NAMES = ('GRASS2004', 'STLEAF2001')


def zero(c):
    return sum(c[k] for k in ('empty', 'masked', 'covered', 'mixed'))


def validate(c):
    if c['bad'] or c['chosen'] > c['hits'] or c['ready'] + c['refused'] != c['chosen']:
        raise ValueError('bad or incomplete draw queries')
    if zero(c) > c['ready'] or c['zero_primitives'] > c['primitives']:
        raise ValueError('invalid zero-draw totals')
    if not (c['live'] <= c['both'] <= min(c['alpha'], c['depth']) and
            c['alpha'] + c['depth'] - c['both'] <= c['raw'] and c['zero_area'] + c['both'] <= c['raw']):
        raise ValueError('inconsistent sample counts')


def add_parts(current, row, detail):
    if detail[:3] != row[:3]:
        raise ValueError('wrong split window or program')
    current.update(dict(zip(PART_KEYS, map(int, detail[3:]), strict=True)))
    c = current
    if c['lists'] + c['strips'] != c['ready'] or c['parents'] + zero(c) != c['ready']:
        raise ValueError('missing split or wrong parent count')
    if not c['parents'] <= c['runs'] <= c['parents'] + c['shortened'] or c['shortened'] > c['parents']:
        raise ValueError('impossible contiguous ranges')
    if c['split_area'] != c['raw'] or c['split_primitives'] != c['primitives']:
        raise ValueError('wrong split totals')
    if (c['extra_primitives'] + c['zero_primitives'] > c['primitives'] or
            c['extra_area'] + c['zero_area'] + c['both'] > c['raw']):
        raise ValueError('double-counted invisible ranges')


def windows(text, start, stop, hz):
    if 'FoliageAreaError:' in text or hz <= 0 or stop <= start:
        raise ValueError('failed diagnostic or timing')
    lines = ROW.findall(text)
    details = PART.findall(text)
    if len(details) != text.count('FoliageParts:') or (details and len(details) != len(lines)):
        raise ValueError('incomplete split log')
    if not lines or len(lines) % 2 or len(lines) != text.count('FoliageArea:'):
        raise ValueError('incomplete coverage log')
    totals = [Counter(), Counter()]
    length = previous = 0
    for i in range(0, len(lines), 2):
        a, b = lines[i:i+2]
        lo, hi = int(a[0]), int(a[1])
        if (hi <= lo or a[:2] != b[:2] or (a[2], b[2]) != ('0', '1') or (previous and previous != lo)):
            raise ValueError('unpaired or discontinuous windows')
        previous = hi
        if lo < start or hi > stop:
            continue
        if not hz <= hi-lo <= 1.25*hz:
            raise ValueError('wrong sampling period')
        length += hi-lo
        for counts, row in zip(totals, (a, b)):
            current = dict(zip(KEYS, map(int, row[3:]), strict=True))
            validate(current)
            if details:
                add_parts(current, row, details[i + int(row[2])])
            counts.update(current)
    if not length or length < stop-start-2.5*hz or any(not c['ready'] or not c['raw'] or not c['primitives'] for c in totals):
        raise ValueError('insufficient coverage')
    return length/hz, totals


def capture(slot):
    summary = (slot / 'summary.md').read_text()
    log = (slot / 'OBVR.log').read_text(errors='replace')
    dll, ini, config = controls.read(slot, True, None)
    if not dll or not ini:
        raise ValueError('missing probe')
    hashes = shader_trials.packages(summary, (slot.parent.parent / 'shaders.sha256').read_text())
    if hashes['shaderpackage017.sdp'] != '50d24b5b63d6b7b7b0381c4eebd8da11b467f38201dbf88d504fa8cc8e3e72cc':
        raise ValueError('expected stock shaders')
    views = pose.captures(log)
    pose.compare(views, same_patches=True)
    desktop = 'Render.Enabled=0 ' in config.mode
    if desktop:
        hz, rows, marks, _ = frames.read_run(slot, True, '1280x800')
        _, pairs = frames.select(rows, marks, 'forest', 'finish', 3*hz, None)
        expected = sum(marks['forest'] + 3*hz <= r.end <= marks['finish'] for r in rows) - 1
        if not pairs or len(pairs) != expected:
            raise ValueError('incomplete desktop window')
    else:
        _, refresh = stereo.headset(summary, log)
        if refresh != 90:
            raise ValueError('expected 90 Hz')
        data = stereo.read_capture(slot)
        count, _, _ = stereo.measure_windows(data, log, ['forest:finish'], 3, None)
        if count != 2:
            raise ValueError('expected both eyes')
        hz = data[0]['qpc_frequency']
        marks = {name: int(t) for name, t in controls.MARK.findall(log)}
    text = (slot / 'plugin-logs/OBNG.log').read_text(errors='replace')
    seconds, totals = windows(text, marks['forest']+3*hz, marks['finish'], hz)
    print(slot.name, dll, ini.digest, config.power, f'{seconds:.3f}s', *views)
    return totals


def rejection(c):
    """Fraction of all raw samples rejected within draws with at least one survivor."""
    return ((c['raw'] - c['zero_area'] - c['both']) / c['raw'],
            max(0, c['raw'] - c['zero_area'] - c['depth']) / c['raw'])


def show(totals):
    for name, c in zip(NAMES, totals, strict=True):
        print(name, *(f'{k}={c[k]}' for k in KEYS))
        print(f"Zero draws {zero(c)/c['ready']:.2%}, their area {c['zero_area']/c['raw']:.2%}, "
              f"their primitives {c['zero_primitives']/c['primitives']:.2%}")
        print(f"Earlier depth rejects {1-c['depth']/c['raw']:.2%} of raw, "
              f"alpha alone rejects {1-c['alpha']/c['raw']:.2%}, live {c['live']/c['raw']:.2%}")
        if 'lists' in c:
            print(name, *(f'{k}={c[k]}' for k in PART_KEYS))
            print(f"Additional zero area {c['extra_area']/c['raw']:.2%}, "
                  f"additional zero primitives {c['extra_primitives']/c['primitives']:.2%}")
        partial, lower = rejection(c)
        print(f"Within nonempty draws, {partial:.2%} of all raw samples fail one or both tests, "
              f"at least {lower:.2%} fail earlier depth")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slot', type=Path)
    args = parser.parse_args()
    try:
        show(capture(args.slot))
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
