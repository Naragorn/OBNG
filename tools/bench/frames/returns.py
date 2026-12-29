#!/usr/bin/env python3
"""Repeat the market to woods round trip or report its desktop visits."""

import argparse
import bisect
import csv
from pathlib import Path
import re
from statistics import mean

import frames
import host

BASE = Path(__file__).resolve().parents[2] / 'hand-scripts/obng-market-return.txt'
DESTINATIONS = ('market', 'woods', 'repeat')
MOVES = ('out', 'woods-setup', 'woods', 'back', 'second', 'repeat')
RATE = 10_000_000


def scenario(base, cycles):
    if not 1 <= cycles <= 12:
        raise ValueError('expected 1 to 12 round trips')
    start = base.index('console-at out ')
    end = base.index('expect ', start)
    first = base.index('mark out\n', end)
    last = base.index('mark done\n', first)

    def repeated(part):
        def rename(m, i):
            return m[1] + m[2] + str(i) if m[2] in MOVES else m[0]
        return ''.join(re.sub(r'^((?:console-at|mark) )(\S+)', lambda m: rename(m, i), part, flags=re.M)
                       for i in range(1, cycles + 1))

    return base[:start] + repeated(base[start:end]) + base[end:first] + repeated(base[first:last]) + base[last:]


def visits(marks):
    names = list(marks)
    if names[:3] != ['ready', 'first', 'market'] or names[-1] != 'done':
        raise ValueError('incomplete trip')
    if any(marks[a] >= marks[b] for a, b in zip(names, names[1:])):
        raise ValueError('marks out of order')
    count, rest = divmod(len(names) - 4, len(MOVES))
    if not count or rest:
        raise ValueError('missing leg')
    plain = count == 1 and names[3] == 'out'
    suffixes = [''] if plain else list(map(str, range(1, count + 1)))
    if names[3:-1] != [m + i for i in suffixes for m in MOVES]:
        raise ValueError('missing or misplaced visit')
    return [(a, b) for a, b in zip(names, names[1:]) if a.rstrip('0123456789') in DESTINATIONS]


def loads(log, marks):
    # OBVR CameraHook.cpp limits g_loadTraceDumps to the first six
    # pre-load dumps. The completion record is emitted on every load.
    expected = ['startup', 'startup'] + [
        n for n in marks if n.rstrip('0123456789') in ('ready', 'out', 'back')]
    current, pending = 'startup', None
    finished, values, starts = [], [], []
    for line in log.splitlines():
        if line.startswith('HandScript: mark '):
            current = line.split()[2]
        if line.startswith('Load trace: a load starts'):
            if pending is not None:
                raise ValueError('overlapping load starts')
            pending = current
        m = re.match(r'Load trace: the load took ([.\d]+) ms - (\d+) passes .*?, (\d+) presents', line)
        if m:
            if pending is not None and pending != current:
                raise ValueError('load crossed a mark')
            starts.append(pending is not None)
            finished.append(current)
            values.append((float(m[1]), int(m[2]), int(m[3])))
            pending = None
    if pending is not None or finished != expected:
        raise ValueError(f'expected loads at {expected}, found {finished}, pending {pending}')
    capped = [i < 6 for i in range(len(expected))]
    if starts != capped and not all(starts):
        raise ValueError('missing or misplaced load start')
    return values


def check_spacing(rows, marks, outside_gaps):
    for a, b in zip(rows, rows[1:]):
        lo, hi = a['tick'], b['tick']
        if hi <= lo:
            raise ValueError(f'host clock did not advance at {lo}..{hi}')
        if b['io_read_bytes'] < a['io_read_bytes'] or b['cpu_ticks'] < a['cpu_ticks']:
            raise ValueError(f'host counter reset at {lo}..{hi}')
        if hi - lo < 2 * RATE:
            continue
        gap = f'host gap {(hi-lo)/RATE:.7f} s at {lo}..{hi}'
        if hi <= marks['ready']:
            gap += f" ending {(marks['ready']-hi)/RATE:.3f} s before first mark"
        elif lo >= marks['done']:
            gap += f" starting {(lo-marks['done'])/RATE:.3f} s after last mark"
        else:
            raise ValueError(gap + ' overlapping the scenario')
        if outside_gaps is None:
            raise ValueError(gap)
        outside_gaps.append(gap)


def observations(file, marks, *, outside_gaps=None):
    rows = list(csv.DictReader(file))
    # A terminating process can lose its memory fields while /proc still
    # lists it. Ignore only such a final row after the last requested mark.
    if rows and int(rows[-1]['tick']) > marks['done'] and all(rows[-1][k] == '' for k in host.MEMORY):
        rows.pop()
    if not rows or len({r['pid'] for r in rows}) != 1:
        raise ValueError('no game or several processes')
    for row in rows:
        for k in ('tick', 'pid', *host.MEMORY, 'cpu_ticks', 'io_read_bytes'):
            row[k] = int(row[k])
            if row[k] < 0:
                raise ValueError('negative counter')
    if rows[0]['tick'] > marks['ready'] or rows[-1]['tick'] < marks['done']:
        raise ValueError('host clock or incomplete trace')
    check_spacing(rows, marks, outside_gaps)
    return rows


def transition(rows, ends, name, start, end, rate):
    """Measure one load using the ordered frame ends from frames.decode."""
    if rate <= 0 or start >= end or len(ends) != len(rows):
        raise ValueError('invalid timer frequency or transition window')
    lo, hi = bisect.bisect_right(ends, start), bisect.bisect_right(ends, end)
    if not lo or hi == len(ends) or rows[lo-1].menu:
        raise ValueError(f'no complete transition coverage at {name}')
    edges = [i for i in range(lo, hi) if rows[i-1].menu != rows[i].menu]
    if len(edges) != 2 or not rows[edges[0]].menu or rows[edges[1]].menu:
        raise ValueError(f'expected one menu interval at {name}')
    a, b = edges
    scale = 1000 / rate
    return (name, (ends[a]-ends[a-1])*scale, (ends[b]-ends[a])*scale, (ends[b]-start)*scale)


def changes(rows, marks, rate, *, include_first=False):
    """From the scripted move mark to the first Swap back out of menu mode."""
    visits(marks)
    ends = [r.end for r in rows]
    moves = []
    legs = ('ready', 'out', 'back') if include_first else ('out', 'back')
    for (name, start), (_, end) in zip(marks.items(), list(marks.items())[1:]):
        if name.rstrip('0123456789') not in legs:
            continue
        moves.append(transition(rows, ends, name, start, end, rate))
    return moves


def print_changes(rows, marks, rate, costs=None):
    spans = changes(rows, marks, rate, include_first=costs is not None)
    if costs is not None and len(costs) != len(spans):
        raise ValueError('expected one load per move')
    for index, (name, gap, tail, elapsed) in enumerate(spans):
        extra = ''
        if costs is not None:
            load = costs[index][0]
            extra = f', load {load:.1f} ms, difference {elapsed-load:.1f} ms'
        print(f'{name} first menu gap {gap:.1f} ms, menu tail {tail:.1f} ms, mark to resume {elapsed:.1f} ms{extra}')


def repeated(trips, rate):
    """Pool complete pairs within each destination. Never bridge two visits."""
    groups = {key: ([], []) for key in ('woods', 'repeat')}
    for name, load_ms, kept in trips:
        key = name.rstrip('0123456789')
        if key == 'market':
            continue
        if not kept:
            raise ValueError(f'no intervals during {name}')
        times, pairs = groups[key]
        times.append(load_ms)
        pairs.extend(kept)
    return {key: dict(count=len(times), load_mean=mean(times), load_worst=max(times),
                      **frames.summarize(pairs, rate, 60))
            for key, (times, pairs) in groups.items() if len(times) > 1}


def show(run, csv_path, accept_flat_failure, transitions=False, *, all_transitions=False):
    rate, rows, marks, size = frames.read_run(run, accept_flat_failure, '1280x800')
    windows = visits(marks)
    costs = loads((run / 'OBVR.log').read_text(errors='replace'), marks)
    print(f'{run.name} {size}  load ms, loop passes, presents')
    print('startup', costs[0], 'save', costs[1])
    samples = None
    if csv_path:
        if rate != RATE:
            raise ValueError('host.csv requires 10 MHz QPC aligned to Linux monotonic time')
        with csv_path.open() as f:
            samples = observations(f, marks)
        print('peak MiB', {k: round(max(r[k] for r in samples)/1024, 1)
                           for k in ('VmHWM', 'RssAnon', 'VmSwap')})
        print('physical reads MiB', round(samples[-1]['io_read_bytes']/2**20, 1),
              'AC', sorted({r['ac'] for r in samples}))
    if transitions or all_transitions:
        print_changes(rows, marks, rate, costs[2:] if all_transitions else None)
    trips = []
    for (a, b), cost in zip(windows, costs[2:], strict=True):
        _, kept = frames.select(rows, marks, a, b, 3 * rate, None)
        trips.append((a, cost[0], kept))
        v = frames.summarize(kept, rate, 60)
        info = ''
        if samples is not None:
            inside = [r for r in samples if marks[a] + 3*rate <= r['tick'] <= marks[b]]
            if not inside:
                raise ValueError(f'no samples during {a}')
            info = ' mean RSS / anon MiB %.1f / %.1f' % tuple(
                mean(r[k] for r in inside)/1024 for k in ('VmRSS', 'RssAnon'))
        print(a, cost, ('ms {mean:.3f} {p95:.3f} {p99:.3f} {worst:.3f} '
                        'over {over}/{n} active {active}').format(**v) + info)

    for group, v in repeated(trips, rate).items():
        print(group, ('{count} visits, load mean / max {load_mean:.1f} / {load_worst:.1f} ms, '
                      'pooled ms {mean:.3f} {p95:.3f} {p99:.3f} {worst:.3f} '
                      'over {over}/{n} active {active}').format(**v))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument('--cycles', type=int)
    action.add_argument('--run', type=Path)
    parser.add_argument('--host', type=Path)
    parser.add_argument('--allow-missing-eyes', action='store_true')
    times = parser.add_mutually_exclusive_group()
    times.add_argument('--transitions', action='store_true')
    times.add_argument('--all-transitions', action='store_true', help='include the initial market move and load timers')
    args = parser.parse_args()
    if args.cycles is not None:
        if args.all_transitions:
            parser.error('--all-transitions requires --run')
        print(scenario(BASE.read_text(), args.cycles), end='')
    else:
        show(args.run, args.host, args.allow_missing_eyes, args.transitions,
             all_transitions=args.all_transitions)
