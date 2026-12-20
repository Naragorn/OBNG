"""Join per-visit guard failures to complete Classic or native combat steps."""

import argparse
import csv
import re
from bisect import bisect_right
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean

import combat_lookup as lookup
import combat_report as report
import combat_scoped as scoped


def parse(lines):
    steps = lookup.parse(lines, diagnostics=True)
    if steps[0].mode == 6 and not any(s.hits + s.misses for s in steps):
        raise ValueError('no shadow comparisons')
    by_step = defaultdict(dict)
    allowed = {
        'bypass',
        'structure',
        'combatMethod',
        'notFighting',
        'lifeMethod',
        'flagged',
        'dead',
        'packageMethod',
        'flee',
    }
    for line in lines:
        if not line.startswith('EventReject '):
            continue
        _, serial, why, count, head, actor, same = line.split()
        i, n, first, repeated = map(int, (serial, count, head, same))
        if why not in allowed or not 0 <= i < len(steps) or why in by_step[i]:
            raise ValueError('bad or duplicate reason')
        if not 0 <= first <= n or not 1 <= repeated <= n or not re.fullmatch('[0-9A-F]{8}', actor):
            raise ValueError('invalid fallback count or actor')
        by_step[i][why] = n, first, actor, repeated
    for s in steps:
        if s.events != s.hits + s.misses + sum(r[0] for r in by_step[s.serial].values()):
            raise ValueError(f'unaccounted fallback at {s.serial}')
    return steps, by_step


def extensions(lines, steps):
    results = {}
    for line in lines:
        if not line.startswith('EventExtended '):
            continue
        i, later, pending = map(int, line.split()[1:])
        if not 0 <= i < len(steps) or i in results or steps[i].mode < 6 or not steps[i].fast:
            raise ValueError('unexpected extended search')
        if min(later, pending) < 0 or max(later, pending) > steps[i].hits + steps[i].misses:
            raise ValueError('invalid extended counts')
        results[i] = later, pending
    return results


def guard_costs(row):
    """Keep the original engine calls in the trial arm when no duplicate was proven."""
    result = []
    for arm in [('guardA',), ('guardB', 'guardOriginal')]:
        values = [row[name] for name in arm if name in row]
        result.append((sum(v[0] for v in values), sum(v[1] for v in values), max((v[2] for v in values), default=0)))
    return result


def join_rows(lines, size):
    if 'CombatJoinSources targets=1' not in lines or 'CombatEvents installed join=1 active=1' not in lines:
        raise ValueError('incomplete add trace')
    result = defaultdict(dict)
    for line in lines:
        if not line.startswith('EventAdd '):
            continue
        _, serial, name, count, total, longest, actor = line.split()
        i, n, ticks, peak = map(int, (serial, count, total, longest))
        if name not in {
            'explicit',
            'player',
            'guard',
            'other',
            'playerMember',
            'target',
            'nullEvent',
            'guardA',
            'guardB',
            'guardOriginal',
        }:
            raise ValueError('bad add source')
        if not 0 <= i < size or name in result[i] or n <= 0 or not 0 <= peak <= ticks:
            raise ValueError('invalid add counts')
        if not re.fullmatch('[0-9A-F]{8}', actor):
            raise ValueError('invalid actor')
        # Classic harness QPC (10 MHz), as for the wave marker.
        result[i][name] = n, ticks / 10000, peak / 10000, actor
    trial = 'CombatGuardTrial ABBA' in lines
    a = b = 0
    for i in sorted(result):
        row = result[i]
        control, fast = guard_costs(row)
        a += control[0]
        b += fast[0]
        if (trial and 'guard' in row) or (not trial and a + b):
            raise ValueError('inconsistent guard trial')
        # A, B, B, A across attempts. Each logged step must end on a valid prefix.
        if a - b != (0, 1, 0, -1)[(a + b) % 4]:
            raise ValueError('unbalanced guard trial')
    return result


def script_peaks(lines):
    """Longest inclusive calls over 1 ms. Never add these to exclusive times."""
    tags = [line.split()[1:] for line in lines if line.startswith('TimedScript ')]
    stamps = {row[0] for row in tags}
    scopes = {}
    for line in lines:
        if not stamps or not line.startswith('Scoped '):
            continue
        _, end, rate, bad, *fields = line.split()
        if end in stamps and bad == '0':
            scopes[end] = int(rate), {k: int(v.split('/')[1]) for k, v in (f.split('=') for f in fields)}
    peaks = defaultdict(dict)
    for stamp, name, script, ref, raw in tags:
        rate, totals = scopes.get(stamp, (0, {}))
        end, ticks = int(stamp) // 10, int(raw)
        if not 0 < rate <= ticks <= totals.get(name, 0) or name in peaks[end]:
            raise ValueError('invalid script duration or scope')
        if not all(re.fullmatch('[0-9A-F]{8}', form) for form in (script, ref)):
            raise ValueError('invalid script or owner')
        peaks[end][name] = script, ref, round(ticks / rate, 4)
    return peaks


def describe_joins(steps, start, joins, peaks):
    calls, totals = Counter(), Counter()
    last_wave = [s for s in steps if s.end > start]
    for s in last_wave:
        for name, (n, ms, _, _) in joins[s.serial].items():
            calls[name] += n
            totals[name] += ms
    print('last wave add calls and ms', [(k, calls[k], round(ms, 2)) for k, ms in totals.most_common()])
    if calls['guardA'] or calls['guardB'] or calls['guardOriginal']:
        arms = [guard_costs(joins[s.serial]) for s in last_wave]
        for label, rows in zip(('A', 'B'), zip(*arms)):
            count = sum(r[0] for r in rows)
            if not count:
                raise ValueError('missing guard arm')
            print(
                'guard',
                label,
                'calls, us/call, worst call and step contribution ms',
                count,
                round(1000 * sum(r[1] for r in rows) / count, 4),
                max(r[2] for r in rows),
                round(max(r[1] for r in rows), 4),
            )
    times = sorted(peaks)
    for s in sorted(last_wave, key=lambda s: s.us - s.ns / 1000, reverse=True)[:3]:
        print(
            'compare step' if s.mode == 6 else 'outside lookup',
            s.serial,
            round(s.us / 1000 - s.ns / 1e6, 3),
            'add calls, ms, peak, actor',
            joins[s.serial],
        )
        for stamp in times[bisect_right(times, s.end - s.us) : bisect_right(times, s.end)]:
            print('longest inclusive script, reference, ms', peaks[stamp])


def align(steps, parts):
    """Match a phase end to (previous step tick, current step tick]."""
    times = [t for t, _ in parts]
    if times != sorted(times):
        raise ValueError('unordered phases')
    result = {}
    for step in steps:
        lo = bisect_right(times, step.end - step.us)
        hi = bisect_right(times, step.end)
        if hi != lo + 1:
            raise ValueError(f'expected one phase row at {step.serial}, got {hi - lo}')
        result[step.serial] = parts[lo][1]
    return result


def read(folder, mode='stress'):
    if (folder / 'OBVR.log').exists():
        list(report.classic_windows(folder, mode))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        start = int(re.search(r'HandScript: mark wave150 .*?tick (\d+)\)', log).group(1)) // 10
        lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
        parts = [(s.end // 10, {k: v.own for k, v in s.stats.items()}) for s in scoped.parse(lines, scope='step')]
    else:
        list(report.native_windows(folder, mode))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        start = round((report.native_starts(log, mode)[150] + origin) * 1e6)
        lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
        with (folder / 'FPSPhases.csv').open() as stream:
            parts = [
                (round(float(r['t_ms']) * 1000), {k: float(v) for k, v in r.items() if k not in ('in_world', 't_ms')})
                for r in csv.DictReader(stream)
                if r['in_world'] == '1'
            ]
    steps, reasons = parse(lines)
    if any(line.startswith('CombatJoinSources ') for line in lines):
        describe_joins(steps, start, join_rows(lines, len(steps)), script_peaks(lines))
    if steps[0].mode >= 6:
        expanded = extensions(lines, steps)
        print(
            'accepted with later fighter, pending flight (lower bound)',
            sum(n for n, _ in expanded.values()),
            sum(n for _, n in expanded.values()),
        )
    return start, steps, reasons, parts


def describe(rows, by_step):
    totals, heads, refs = Counter(), Counter(), Counter()
    for s in rows:
        for why, (n, first, form, count) in by_step[s.serial].items():
            totals[why] += n
            heads[why] += first
            if form != '00000000':
                refs[why, form] += count
    print(
        'steps',
        len(rows),
        'queries',
        sum(s.queries for s in rows),
        'visits',
        sum(s.events for s in rows),
        'rejected',
        sum(totals.values()),
        dict(totals),
        'head',
        dict(heads),
        'actor lower bounds',
        refs.most_common(3),
    )


def phases(rows, parts):
    aligned = align(rows, parts)
    totals = Counter()
    for item in aligned.values():
        totals.update(item)
    print(
        'mean step/lookup ms',
        round(mean(s.us for s in rows) / 1000, 3),
        round(mean(s.ns for s in rows) / 1e6, 4),
        'exclusive means',
        [(k, round(v / len(rows), 3)) for k, v in totals.most_common(9)],
    )
    for s in sorted(rows, key=lambda s: s.us - s.ns / 1000, reverse=True)[:3]:
        costs = aligned[s.serial]
        print(
            'serial',
            s.serial,
            'step, lookup, outside phases',
            s.us / 1000,
            round(s.ns / 1e6, 4),
            round(s.us / 1000 - sum(costs.values()), 3),
            [(k, round(v, 3)) for k, v in Counter(costs).most_common(8)],
        )


def arm_rejections(steps, reasons, start, end):
    results = []
    for arm in lookup.groups(steps, start, end):
        counts = Counter()
        for s in arm:
            counts.update({why: row[0] for why, row in reasons[s.serial].items()})
        results.append((sum(s.events for s in arm), dict(counts)))
    return results


def flight_bursts(steps, reasons, start):
    """Explore consecutive complete seconds with over 90% flight rejection in the prior arm."""
    limit = min(60, (steps[-1].end - start) // 1000000)
    visits, flight = Counter(), Counter()
    for s in steps:
        second = (s.end - start) // 1000000
        if s.fast or not 0 <= second < limit:
            continue
        visits[second] += s.events
        if 'flee' in reasons[s.serial]:
            flight[second] += reasons[s.serial]['flee'][0]
    bursts = []
    begin = 0
    for second in range(limit + 1):
        if 10 * flight[second] > 9 * visits[second]:
            continue
        if second - begin >= 2:
            bursts.append((begin, second))
        begin = second + 1
    return bursts


def summarize(folder, mode='stress'):
    start, steps, reasons, parts = read(folder, mode)
    describe(steps, reasons)
    windows = [(5, 15), (21, 24)]
    if steps[-1].end >= start + 60000000:
        windows.append((24, 60))
    for lo, hi in windows:
        rows = [s for s in steps if s.end - s.us >= start + lo * 1000000 and s.end <= start + hi * 1000000]
        if not rows:
            raise ValueError('empty window')
        print('wave 150', lo, hi, 'coverage', round(sum(s.us for s in rows) / (hi - lo) / 1e6, 3))
        describe(rows, reasons)
        if steps[0].mode != 6:
            phases(rows, parts)
        if steps[0].mode in (7, 8):
            begin, end = start + lo * 1000000, start + hi * 1000000
            print('visits and rejects, prior then expanded', arm_rejections(steps, reasons, begin, end))
            lookup.compare(steps, begin, end)
    if steps[0].mode in (7, 8):
        for lo, hi in flight_bursts(steps, reasons, start):
            begin, end = start + lo * 1000000, start + hi * 1000000
            print('exploratory control flight burst', lo, hi, arm_rejections(steps, reasons, begin, end))
            if all(lookup.groups(steps, begin, end)):
                lookup.compare(steps, begin, end)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--mode', choices=['stress', 'guards'], default='stress')
    args = parser.parse_args()
    summarize(args.folder, args.mode)
