"""What the scene pass costs in the VR fight, and what a cheaper one could reach (knowledge/combat-vr.md).

Usage: vr_scene.py <list>    lines of "<package name> <run's slot directory>", as the runs were made
One line a run: work, scene pass, present and the rest a frame, the modules inside the pass, and the share of the
frames that would fit into 90 Hz with the scene pass at a part of its cost. From wave50 + 5 s to check50."""

import bisect
import collections
import csv
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
from statistics import mean

BUDGET = 1000 / 90
MS = 1e4  # capture ticks a millisecond
FACTORS = (1, 0.75, 0.5, 0.25, 0)


def fits(rest, scene, factor, budget=BUDGET):
    """Percent of the frames within the budget with the scene pass at `factor` of its cost."""
    return 100 * mean(r + factor * s <= budget for r, s in zip(rest, scene))


def spans(events, marks):
    """Work, scene and present of every frame, a frame being what lies between two pose waits."""
    waits = sorted(w for w in events['poses_wait'] if marks[0] <= w[0] < marks[1])
    starts = [w[0] for w in waits]
    inside = {'scene_pass': [0] * (len(waits) - 1), 'present': [0] * (len(waits) - 1)}
    for kind, sums in inside.items():
        for start, end in events[kind]:
            i = bisect.bisect_right(starts, start) - 1
            if 0 <= i < len(sums):
                sums[i] += (end - start) / MS
    work = [(b[0] - a[1]) / MS for a, b in zip(waits, waits[1:])]
    return work, inside['scene_pass'], inside['present']


def modules(capture, scenes, marks, frames):
    """Milliseconds a frame inside the scene pass by module, from the sampler."""
    pages = {int(r['page'], 16): r['module'] for r in csv.DictReader(open(capture / 'samples-modules.csv'))}
    scenes = sorted(scenes)
    starts = [s[0] for s in scenes]
    count, total = collections.Counter(), 0
    for row in csv.DictReader(open(capture / 'samples.csv')):
        tick = int(row['tick'])
        if not marks[0] <= tick < marks[1]:
            continue
        total += 1
        i = bisect.bisect_right(starts, tick) - 1
        if i >= 0 and tick <= scenes[i][1]:
            eip = int(row['eip'], 16)
            count['Oblivion.exe' if 0x401000 <= eip < 0xA30000 else pages.get(eip >> 16, '?')] += 1
    each = (marks[1] - marks[0]) / MS / total / frames
    return ', '.join(f'{name} {n * each:.2f}' for name, n in count.most_common(8))


def report(line):
    name, folder = line.split()
    folder = Path(folder)
    capture = folder / 'OBVR-performance-1'
    log = (folder / 'OBVR.log').read_text(errors='replace')
    at = {k: int(t) for k, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    marks = at['wave50'] + 5000 * MS, at['check50']
    events = collections.defaultdict(list)
    for row in csv.DictReader(open(capture / 'cpu_events.csv')):
        events[row['event_type']].append((int(row['start_tick']), int(row['end_tick'])))
    work, scene, present = spans(events, marks)
    rest = [w - s for w, s in zip(work, scene)]
    share = ', '.join(f'{f:g}: {fits(rest, scene, f):.1f}%' for f in FACTORS)
    return (f'{name} {folder.name} {len(work)} frames: work {mean(work):.2f}, scene {mean(scene):.2f}, present {mean(present):.2f}, '
            f'without scene {mean(rest):.2f}\n    in the scene: {modules(capture, events["scene_pass"], marks, len(work))}\n'
            f'    frames within {BUDGET:.2f} ms with the scene at a part of its cost: {share}')


if __name__ == '__main__':
    lines = [line for line in open(sys.argv[1]) if line.strip()]
    with ProcessPoolExecutor(4) as pool:
        print('\n'.join(pool.map(report, lines)))
