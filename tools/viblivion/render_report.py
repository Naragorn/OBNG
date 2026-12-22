"""Audit private Gold Road scene timings. All stage times are exclusive main-thread milliseconds."""

import argparse
import csv
import re
from dataclasses import dataclass
from pathlib import Path

import combat_fifty as fifty
import combat_report as report
import vr_ab

STAGES = ['other', 'driver', 'walk', 'finish', 'alpha', 'list', 'record', 'shape', 'plain', 'skin']
API = ['vs_const', 'ps_const', 'draw', 'texture', 'sampler', 'render', 'stream', 'indices', 'decl', 'misc']


@dataclass
class Sample:
    lo: int
    hi: int
    cycles: int
    mode: int
    frames: int
    visits: int
    costs: list


def parse(line):
    _, *items = line.split()
    lo, hi, cycles, errors, mode, frames, visits = map(int, items[:7])
    pairs = [tuple(map(int, item.split('/'))) for item in items[7:]]
    if hi <= lo or cycles <= 0 or errors or mode not in (0, 1) or frames != 8 or visits < 0:
        raise ValueError(f'bad scene sample {line}')
    if len(pairs) != len(STAGES) or sum(ticks for ticks, _ in pairs) > cycles:
        raise ValueError('bad stage coverage')
    if any(t < 0 or n < 0 or (t and not n) for t, n in pairs):
        raise ValueError('missing stage counter')
    if not mode and (visits or any(n for _, n in pairs[1:])):
        raise ValueError('detailed counts in reference')
    return Sample(lo, hi, cycles, mode, frames, visits, pairs)


def blocks(lines):
    rows = [parse(line) for line in lines if line.startswith('RenderCost ')]
    if not rows or len(rows) % 2:
        raise ValueError('incomplete scene pairs')
    result = []
    prev = None
    for a, b in zip(rows[::2], rows[1::2], strict=True):
        if (a.mode, b.mode) != (0, 1) or (a.lo, a.hi, a.cycles) != (b.lo, b.hi, b.cycles):
            raise ValueError('misaligned samples')
        if prev is not None and prev != a.lo:
            raise ValueError('non-contiguous scene data')
        result.append((a.lo / 1e9, a.hi / 1e9, a, b))
        prev = a.hi
    return result


def longest(rows, spans, start, end):
    choices = []
    for a, b in spans:
        if b <= start or a >= end:
            continue
        selected = [(s, e) for s, e, _, _ in rows if max(start, a) <= s and e <= min(end, b)]
        if selected:
            choices.append((selected[0][0], selected[-1][1]))
    return max(choices, key=lambda span: span[1] - span[0], default=None)


def collect(rows, start, end):
    selected = [(s, e, a, b) for s, e, a, b in rows if start <= s and e <= end]
    if not selected or start < rows[0][0] or end > rows[-1][1]:
        raise ValueError('missing scene interval')
    n = sum(b.frames for _, _, _, b in selected)
    values = {'frames': 2 * n, 'visits': sum(b.visits for _, _, _, b in selected) / n, 'reference': 0.0}
    for _, _, a, b in selected:
        factor = (b.hi - b.lo) / 1e6 / b.cycles / n
        values['reference'] += a.costs[0][0] * factor
        for tag, (ticks, calls) in zip(STAGES, b.costs, strict=True):
            values[tag] = values.get(tag, 0) + ticks * factor
            values[tag + '_n'] = values.get(tag + '_n', 0) + calls / n
    values['scene_ms'] = sum(values[tag] for tag in STAGES)
    if not values['reference'] or not values['scene_ms']:
        raise ValueError('no scene timings')
    return values


def api_cost(rows, lines, start, end):
    remaining = {b.lo for s, e, _, b in rows if start <= s and e <= end}
    n = len(remaining) * 8
    totals = {key: [0, 0, 0] for key in API}
    for line in lines:
        if not line.startswith('RenderStates '):
            continue
        _, lo, errors, *parts = line.split()
        if not start <= int(lo) / 1e9 < end:
            continue
        if int(errors) or int(lo) not in remaining:
            raise ValueError('inconsistent API data')
        remaining.remove(int(lo))
        for key, item in zip(API, parts, strict=True):
            ticks, calls, skips = map(int, item.split('/'))
            if ticks < 0 or not 0 <= skips <= calls:
                raise ValueError('invalid state totals')
            totals[key][0] += ticks
            totals[key][1] += calls
            totals[key][2] += skips
    if not n or remaining:
        raise ValueError('missing API buckets')
    return {key: (t / 10000 / n, c / n, d / n) for key, (t, c, d) in totals.items()}


def add_times(row, n, names, parts, totals, prefix=''):
    factor = (row.hi - row.lo) / 1e6 / row.cycles / n
    total = 0
    for tag, item in zip(names, parts, strict=True):
        ticks, calls = map(int, item.split('/'))
        if ticks < 0 or calls < 0 or (ticks and not calls):
            raise ValueError('invalid child timing')
        key = prefix + tag
        ms, count = totals.get(key, (0, 0))
        totals[key] = (ms + ticks * factor, count + calls / n)
        total += ticks
    return total


def pack_cost(rows, lines, start, end):
    remaining = {b.lo: b for s, e, _, b in rows if start <= s and e <= end}
    n = len(remaining) * 8
    totals = {}
    for line in lines:
        if not line.startswith('RenderPacks '):
            continue
        _, lo, *parts = line.split()
        if not start <= int(lo) / 1e9 < end:
            continue
        row = remaining.pop(int(lo), None)
        if row is None:
            raise ValueError('unknown pack interval')
        total = add_times(row, n, ('return', 'layout', 'skip', 'other'), parts, totals)
        if total > sum(ticks for ticks, _ in row.costs):
            raise ValueError('packing exceeds scene time')
    if not n or remaining:
        raise ValueError('missing pack intervals')
    return totals


def shader_cost(rows, lines, start, end):
    remaining = {(b.lo, i): b for s, e, _, b in rows if start <= s and e <= end for i in (0, 1)}
    n = len(remaining) * 4
    names = ('pre', 'update', 'setup', 'transform', 'programs', 'geometry', 'post', 'cleanup')
    totals = {}
    for line in lines:
        if not line.startswith('RenderSlots '):
            continue
        _, lo, kind, *parts = line.split()
        if not start <= int(lo) / 1e9 < end:
            continue
        row = remaining.pop((int(lo), int(kind)), None)
        if row is None:
            raise ValueError('unknown shader interval')
        owner = ('plain', 'skin')[int(kind)]
        total = add_times(row, n, names, parts, totals, owner + '_')
        if total > row.costs[STAGES.index(owner)][0]:
            raise ValueError('slot timings exceed primitive time')
    if not n or remaining:
        raise ValueError('missing shader buckets')
    return totals


def native(folder):
    # Reuse the existing command, frame, phase, device and menu checks.
    list(fifty.native_data(folder, False))
    log = (folder / 'Harness.log').read_text(errors='replace')
    marks = fifty.schedule(log, False, True)
    with (folder / 'FPSFrames.csv').open() as stream:
        raw = list(csv.DictReader(stream))
    with (folder / 'FPSPhases.csv').open() as stream:
        phases = list(csv.DictReader(stream))
    offset = fifty.frame_origin(raw, phases)
    frames = [(float(r['t_ms']) / 1000 + offset, float(r['frame_ms']), int(r['in_world'])) for r in raw]
    counts = [(t, t, int(r['pc']), int(r['total'])) for r, (t, _, _) in zip(raw, frames, strict=True)]
    lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
    return marks, frames, counts, lines


def classic(folder):
    if list(folder.glob('OBVR-performance-*')):
        return classic_stereo(folder)
    list(fifty.classic_data(folder, False))
    marks = fifty.schedule((folder / 'OBVR.log').read_text(errors='replace'), False, False)
    (path,) = (folder / 'mangohud').glob('Oblivion_*[0-9].csv')
    base = report.capture_start(folder, report.mangohud.start_of(path.name))
    offset = float((folder / 'clock.txt').read_text()) - base
    frames = [(t - offset, ms, 1) for t, ms in report.mangohud.rows(path.read_text())]
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    counts = [(a / 1e7, b / 1e7, pc, tot) for a, b, _, _, pc, tot in fifty.intervals(lines)]
    return marks, frames, counts, lines


def classic_stereo(folder):
    """A COMBAT_VR=1 run. A frame runs from one end of the pose wait to the next, so its length is the beat, not the work."""
    vr_ab.load(folder)
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    frames = [(end, (end - start) * 1000, 1) for start, end, _, _ in vr_ab.beats(vr_ab.pose_waits(folder))]
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    counts = [(a / 1e7, b / 1e7, pc, tot) for a, b, _, _, pc, tot in fifty.intervals(lines)]
    return marks, frames, counts, lines


def summarize(rows, frames, counts, lines, start, end, is_native):
    values = collect(rows, start, end)
    first, last = (
        next(s for s, _, _, _ in rows if s >= start),
        next(e for _, e, _, _ in reversed(rows) if e <= end),
    )
    pairs = [(pc, total) for a, b, pc, total in counts if b >= first and a <= last]
    totals = [total for _, total in pairs]
    stats = fifty.distribution(frames, first, last)
    if abs(stats['frames'] - values['frames']) > 3:
        raise ValueError('frame coverage mismatch')
    values['est_scene'] = (values['scene_ms'] + values['reference']) / 2
    if not is_native:
        cost = fifty.breakdown.classic(lines, round(first * 1e7), 0, last - first)
        values['draw_timer'] = cost.milliseconds['draw'] / cost.steps
        values['process'] = cost.milliseconds['process'] / cost.steps
    print(f'{first:.6f}..{last:.6f} active {min(totals)}..{max(totals)}')
    print(' '.join(f'{k}={v:.3f}' for k, v in stats.items()))
    print(' '.join(f'{k}={v:.3f}' for k, v in values.items()))
    if any(line.startswith('RenderSlots ') for line in lines):
        shader = shader_cost(rows, lines, first, last)
        print(' '.join(f'{key}={ms:.3f}/{calls:.1f}' for key, (ms, calls) in shader.items()))
    if any(line.startswith('RenderPacks ') for line in lines):
        packs = pack_cost(rows, lines, first, last)
        print(' '.join(f'pack_{key}={ms:.3f}/{calls:.1f}' for key, (ms, calls) in packs.items()))
    if is_native:
        costs = api_cost(rows, lines, first, last)
        print(' '.join(f'{k}={ms:.3f}/{calls:.1f}/{skipped:.1f}' for k, (ms, calls, skipped) in costs.items()))


def show(folder):
    is_native = (folder / 'Harness.log').exists()
    marks, frames, counts, lines = (native if is_native else classic)(folder)
    rows = blocks(lines)
    spans = fifty.exact_spans(counts)
    windows = fifty.windows(marks)
    if 'return50' in marks:
        match = longest(rows, spans, marks['return50'], marks['reverse50'])
        if match:
            windows.append(('50 at 0 degrees', *match))
        match = longest(rows, spans, marks['reverse50'], marks['check50'])
        if match:
            windows.append(('50 at 180 degrees', *match))
    for title, start, end in windows:
        print(title)
        if frames[0][0] > start:
            print('left out, the capture starts later')
            continue
        summarize(rows, frames, counts, lines, start, end, is_native)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    show(parser.parse_args().folder)
