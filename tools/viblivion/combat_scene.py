"""Summarize combat creation and scene dependencies from isolated stress runs."""

import argparse
import re
from collections import Counter
from pathlib import Path

import combat_periodic as periodic
import combat_report as report

ORIGIN = 'new pc1 pc2 old1 old2 pair oldPC maxPrior noPC queries empty multi hits max player playerHits lost'
SKELETON = 'roots ns transforms controllers collisions upward shared skin bones skinNs rootsCollision rootsController nested lost'


def aggregate(lines, lo=0, hi=2**63):
    totals = {k: Counter() for k in ('combat', 'detect', 'skeleton')}
    last = Counter()
    for line in lines:
        if not line.startswith(('CombatOrigin ', 'Skeleton ')):
            continue
        tag, tick, *fields = line.split()
        name = 'skeleton' if tag == 'Skeleton' else fields.pop(0)
        if tag != 'Skeleton' and name not in ('combat', 'detect'):
            raise ValueError(f'unknown source {name}')
        tick = int(tick)
        schema = SKELETON if name == 'skeleton' else ORIGIN
        data = {k: int(v) for k, v in (f.split('=') for f in fields)}
        if len(data) != len(fields) or list(data) != schema.split() or tick <= last[name]:
            raise ValueError(f'incomplete or unordered {name}')
        last[name] = tick
        if data['lost'] or min(data.values()) < 0:
            raise ValueError(f'lost {name}')
        if name == 'skeleton':
            if (
                data['shared'] > data['upward']
                or data['skinNs'] > data['ns']
                or max(data['rootsController'], data['rootsCollision']) > data['roots']
                or data['nested']
            ):
                raise ValueError('bad skeleton counts')
        elif (
            data['pair'] > min(data['old1'], data['old2'])
            or data['playerHits'] > data['hits']
            or data['empty'] + data['multi'] > data['queries']
            or data['max'] > data['hits']
        ):
            raise ValueError('bad event counts')
        if lo <= tick < hi:
            if name != 'skeleton':
                for key in ('max', 'maxPrior'):
                    totals[name][key] = max(totals[name][key], data.pop(key))
            totals[name].update(data)
            totals[name]['samples'] += 1
    return totals


def join_steps(lines):
    rows = []
    prev_order = prev_end = None
    for line in lines:
        if not line.startswith('JoinTimes '):
            continue
        order, serial, start, end, fast, calls, ticks = map(int, line.split()[1:])
        if order not in (1, 2) or serial != len(rows) or fast != ((serial % 4 in (1, 2)) != (order == 2)):
            raise ValueError('invalid join timing sequence')
        if rows and (order != prev_order or start != prev_end):
            raise ValueError('incomplete join trace')
        if end <= start or not 0 <= ticks <= end - start or calls < 0:
            raise ValueError('invalid join duration')
        rows.append(periodic.Step(order + 2, start / 10, (end - start) / 10, calls, 0, 0, 0, 0, ticks / 10))
        prev_order, prev_end = order, end
    if not rows:
        raise ValueError('missing join timing')
    return rows


def faster_groups(original, fast):
    wins = seen = 0
    for i in range(0, len(original), 2):
        a, b = original[i : i + 2], fast[i : i + 2]
        count_a, count_b = sum(r.calls for r in a), sum(r.calls for r in b)
        if count_a and count_b:
            wins += sum(r.team_us for r in b) * count_a < sum(r.team_us for r in a) * count_b
            seen += 1
    return wins, seen


def compare_joins(lines, marks):
    steps = join_steps(lines)
    for label, tick, lo, hi in [(150, marks[150], 5, 15), ('late', marks[150], 21, 24)]:
        select = periodic.pairs if label == 150 else periodic.whole_groups
        arms = select(steps, tick / 10 + lo * 1e6, tick / 10 + hi * 1e6)
        print(label, 'groups faster per call / with calls on both sides', faster_groups(*arms))
        for arm, rows in zip(['original', 'fast'], arms):
            calls = sum(r.calls for r in rows)
            total = sum(r.team_us for r in rows)
            m = len(rows)
            print(
                label,
                arm,
                m,
                'steps, calls',
                calls,
                'mean, worst, joins ms/step, us/call',
                round(sum(r.us for r in rows) / m / 1000, 4),
                round(max(r.us for r in rows) / 1000, 4),
                round(total / m / 1000, 4),
                round(total / calls, 4) if calls else 'n/a',
            )


def check_coverage(totals, frames):
    if not totals['samples'] or abs(totals['samples'] - frames) > 2:
        raise ValueError('skeleton samples do not cover the frame window')


def summarize(folder):
    classic = (folder / 'OBVR.log').exists()
    if classic:
        list(report.classic_windows(folder, 'stress'))
        lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
        log = (folder / 'OBVR.log').read_text(errors='replace')
        marks = {int(n): int(t) for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
        if any(l.startswith('JoinTimes ') for l in lines):
            return compare_joins(lines, marks)
        if not any(l.startswith('AllyCensus ') for l in lines) or any(
            re.search(r'(lost|skipped)=[1-9]', l) for l in lines if l.startswith('AllyCensus ')
        ):
            raise ValueError('incomplete ally census')
    else:
        frames = {wave: stats[0] for wave, stats, _ in report.native_windows(folder, 'stress')}
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        marks = {n: round((t + origin) * 1e7) for n, t in report.native_starts(log, 'stress').items()}
        lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
    all_rows = aggregate(lines)
    if not all_rows['combat']['queries'] or not classic and not all_rows['skeleton']['roots']:
        raise ValueError('missing probe')
    for key in ('combat', 'detect'):
        print('whole', key, dict(all_rows[key]))
    for wave, tick in marks.items():
        stats = aggregate(lines, tick + 50000000, tick + 150000000)
        t = stats['skeleton']
        if not classic:
            check_coverage(t, frames[wave])
            n = t['samples']
            print(wave, 'per step', n, {k: round(v / n, 3) for k, v in t.items() if k != 'samples'})
        if wave == 150:
            print(wave, 'combat', dict(stats['combat']))
            print(wave, 'detect', dict(stats['detect']))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
