#!/usr/bin/env python3
"""Summarize complete main-loop intervals from an exclusive Classic harness run."""

import argparse
import math
import re
import statistics
import struct
import sys
from pathlib import Path
from typing import NamedTuple

HEADER = struct.Struct('<8sIIQII')
ROW = struct.Struct('<QQiiII')
SCENE_ROW = struct.Struct('<QQiiIIIIII')


class Frame(NamedTuple):
    begin: int
    end: int
    targeting: int
    active: int
    menu: int
    reserved: int = 0
    objects: int | None = None
    triangles: int | None = None
    batches: int | None = None
    pass_triangles: int | None = None


def decode(data):
    if len(data) < HEADER.size:
        raise ValueError('incomplete trace header')
    magic, stride, capacity, rate, count, invalid = HEADER.unpack_from(data)
    row = {b'OBNGFR01': ROW, b'OBNGFR02': SCENE_ROW}.get(magic)
    if row is None or stride != row.size or rate <= 0:
        raise ValueError('unsupported trace header')
    if invalid or not 2 <= count <= capacity or len(data) != HEADER.size + capacity * stride:
        raise ValueError('incomplete, overflowing or invalid trace')
    frames = []
    end = 0
    payload = memoryview(data)[HEADER.size:HEADER.size + count * stride]
    for fields in row.iter_unpack(payload):
        f = Frame(*fields)
        if f.begin < end or f.end <= f.begin or f.menu > 1 or f.reserved:
            raise ValueError(f'bad clock or flags at frame {len(frames)}')
        if f.targeting < 0 or f.active < 0:
            raise ValueError(f'negative combat counter at frame {len(frames)}')
        frames.append(f)
        end = f.end
    return rate, frames


def check_run(summary, script, log, allow_missing_eyes):
    if 'HandScript: finished' not in log or 'HandScript: WARNING' in log:
        raise ValueError('incomplete script or warning')
    if not re.search(r'^ini Render Enabled=0\s*$', script, re.M):
        raise ValueError('requires a desktop script with VR rendering disabled')
    if not re.search(r'^- exclusive\b', summary, re.M):
        raise ValueError('missing exclusive harness result')
    if summary.splitlines()[0].endswith(' - PASS') and 'Problems:' not in summary:
        return
    problems = summary.partition('Problems:\n')[2].partition('\nNotes:')[0].strip()
    if (allow_missing_eyes and summary.splitlines()[0].endswith(' - FAIL') and
            re.fullmatch(r"""- the stand-in's headset is not the one asked for - missing in the log: """
                         r'''"two \d+x\d+ eye textures ready", "display runs at [\d.]+ Hz", "IPD [\d.]+ mm"''',
                         problems)):
        print(f'Harness FAIL (desktop only) {problems}', file=sys.stderr)
        return
    raise ValueError(f'failed harness check {problems}')


def screen(log, expected):
    if not re.search(r'^Config: Render\.Enabled=0 .*Stereo=none\b', log, re.M):
        raise ValueError('missing flat render configuration in the game log')
    sizes = set(re.findall(r'^Render: back buffer image=\S+ (\d+x\d+) ', log, re.M))
    if len(sizes) != 1:
        raise ValueError('no back buffer or multiple render sizes in the game log')
    actual = sizes.pop()
    if expected and actual != expected:
        raise ValueError(f'expected back buffer {expected}, observed {actual}')
    return actual


def read_run(run, allow_missing_eyes=False, expected=None):
    def text(name):
        return (run / name).read_text(errors='replace')
    log = text('OBVR.log')
    check_run(text('summary.md'), text('script.txt'), log, allow_missing_eyes)
    marks = {}
    for name, tick in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log):
        if name in marks:
            raise ValueError(f'duplicate mark {name}')
        marks[name] = int(tick)
    rate, frames = decode((run / 'plugin-logs/OBNGFrames.log').read_bytes())
    return rate, frames, marks, screen(log, expected)


def select(frames, marks, start, stop, skip, actors):
    if start not in marks or stop not in marks or marks[start] >= marks[stop]:
        raise ValueError(f'missing or reversed marks {start}, {stop}')
    lo, hi = marks[start], marks[stop]
    if frames[0].end > lo or frames[-1].end < hi:
        raise ValueError('trace fails to cover requested marks')
    cuts = [(t, t + skip) for t in marks.values() if skip and t < hi and lo < t + skip]
    kept = []
    eligible = 0
    for i in range(1, len(frames)):
        a, b = frames[i-1], frames[i]
        if a.end < lo or b.end > hi or a.menu or b.menu:
            continue
        if any(a.end < right and b.end > left for left, right in cuts):
            continue
        eligible += 1
        if actors is None or a.active == b.active == actors:
            kept.append((a, b))
    return eligible, kept


def summarize(kept, rate, hz):
    if not kept:
        raise ValueError('no eligible intervals')
    elapsed = sorted(b.end - a.end for a, b in kept)
    scale = 1000 / rate
    swap = [(b.end - b.begin) * scale for _, b in kept]
    other = [(b.begin - a.end) * scale for a, b in kept]
    n = len(kept)
    return dict(n=n, seconds=sum(elapsed)/rate, fps=n*rate/sum(elapsed),
                mean=statistics.mean(elapsed)*scale, p95=elapsed[int(n*0.95)]*scale,
                p99=elapsed[int(n*0.99)]*scale, worst=elapsed[-1]*scale,
                over=sum(t*hz > rate for t in elapsed), swap=statistics.mean(swap),
                outside=statistics.mean(other), active=span(kept, 'active'), targeting=span(kept, 'targeting'))


def span(kept, name):
    values = [getattr(f, name) for pair in kept for f in pair]
    return f'{min(values)}..{max(values)}'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('windows', nargs='+', help='from:to pairs of marks, reported separately')
    parser.add_argument('--size', help='require this actual back buffer size, e.g. 1280x800')
    parser.add_argument('--hz', type=float, default=60)
    parser.add_argument('--skip-after', type=float, default=3, help='seconds to omit after every mark')
    parser.add_argument('--actors', type=int, help='require this many combatants at both ends')
    parser.add_argument('--allow-missing-eyes', action='store_true',
                        help='accept only the missing headset lines in a completed flat run')
    args = parser.parse_args()
    if not math.isfinite(args.hz) or args.hz <= 0 or not math.isfinite(args.skip_after) or args.skip_after < 0:
        parser.error('expected a positive rate and a nonnegative exclusion')
    if args.actors is not None and args.actors < 0:
        parser.error('negative combatant filter')
    try:
        rate, rows, marks, size = read_run(args.run, args.allow_missing_eyes, args.size)
        print(f'{args.run.name}  {size}  {len(rows)} rows, {rate} Hz clock, {args.hz:g} Hz budget')
        missing = False
        for window in args.windows:
            start, stop = window.split(':')
            total, kept = select(rows, marks, start, stop, round(rate * args.skip_after), args.actors)
            if not kept:
                print(f'{window} 0/{total} eligible intervals')
                missing = True
                continue
            print(f'{window} ' + ('{n}/' + str(total) + ' intervals, {seconds:.3f} s, {fps:.2f} FPS, '
                  'ms mean {mean:.3f} p95 {p95:.3f} p99 {p99:.3f} worst {worst:.3f} over {over}, '
                  'Swap {swap:.3f} outside {outside:.3f}, active {active} PC {targeting}').format(
                      **summarize(kept, rate, args.hz)))
        return int(missing)
    except (OSError, ValueError) as err:
        parser.error(str(err))


if __name__ == '__main__':
    sys.exit(main())
