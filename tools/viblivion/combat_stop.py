"""Audit StopCombat ally sweeps. Both timing arms share a step."""

import argparse
import re
from pathlib import Path
from typing import NamedTuple

import combat_report as report


class Sample(NamedTuple):
    calls: int
    built: int
    raw: int
    checks: int
    skipped: int
    wrong: int
    team: int
    whole: int
    longest: int


class Row(NamedTuple):
    mode: int
    end: int
    rate: int
    a: Sample
    b: Sample


def parse(lines):
    rows = []
    a = b = built = 0
    for line in lines:
        if not line.startswith('StopStep '):
            continue
        _, mode, serial, end, rate, *arms = line.split()
        mode, serial, end, rate = map(int, (mode, serial, end, rate))
        if mode not in (2, 3, 4) or rate < 1 or len(arms) != 2 or serial != len(rows):
            raise ValueError('bad mode or missing step')
        if rows and (rows[-1].mode != mode or rows[-1].rate != rate or rows[-1].end >= end):
            raise ValueError('discontinuous clock')
        row = Row(mode, end, rate, *(Sample(*map(int, s.split('/'))) for s in arms))
        for s in (row.a, row.b):
            if min(s) < 0 or s.wrong or s.built > s.calls or not s.skipped <= s.checks <= s.raw:
                raise ValueError(f'bad comparison at {serial}')
            if max(s.longest, s.team) > s.whole or s.whole > s.calls * s.longest or (not s.built and s.raw):
                raise ValueError('inconsistent stage times or work')
        if row.a.built or (mode == 2 and (row.a.calls or row.b.whole)):
            raise ValueError('unexpected control activity')
        a += row.a.calls
        b += row.b.calls
        built += row.b.built
        if mode != 2 and (a - b) * (1 if mode == 3 else -1) != (0, 1, 0, -1)[(a + b) % 4]:
            raise ValueError('unbalanced attempts')
        rows.append(row)
    if not built or (rows[0].mode != 2 and not a):
        raise ValueError('no covered calls')
    return rows


def totals(rows, arm):
    entries = [getattr(row, arm) for row in rows]
    scale = 1000 / rows[0].rate
    out = {k: sum(getattr(e, k) for e in entries) for k in Sample._fields[:6]}
    out.update(
        ms=scale * sum(e.whole for e in entries),
        team_ms=scale * sum(e.team for e in entries),
        peak_ms=scale * max(e.whole for e in entries),
        longest_ms=scale * max(e.longest for e in entries),
    )
    if out['calls']:
        out['us_per_call'] = 1000 * out['ms'] / out['calls']
        out['team_us_per_call'] = 1000 * out['team_ms'] / out['calls']
        out['ms_per_step'] = out['ms'] / len(rows)
    return out


def read(folder):
    if (folder / 'OBVR.log').exists():
        list(report.classic_windows(folder, 'exits'))
        log = (folder / 'OBVR.log').read_text(errors='replace')
        start = int(re.search(r'HandScript: mark wave150 .*?tick (\d+)\)', log).group(1)) // 10
        lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
        rows = parse(lines)
        if f'CombatStop installed mode={rows[0].mode}' not in lines:
            raise ValueError('missing hook')
    else:
        list(report.native_windows(folder, 'exits'))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        start = round((report.native_starts(log, 'exits')[150] + origin) * 1e6)
        rows = parse((folder / 'stdout.log').read_text(errors='replace').splitlines())
    if not rows[0].end < start < rows[-1].end - 22000000:
        raise ValueError('incomplete wave')
    return start, rows


def report_window(label, rows):
    print(label, 'steps', len(rows))
    for arm in ('a', 'b'):
        values = totals(rows, arm)
        print(arm, {k: round(v, 5) for k, v in values.items()})
    if rows[0].mode != 2:
        paired = [r for r in rows if r.a.calls and r.b.calls]
        print('lower per call', sum(r.a.whole * r.b.calls > r.b.whole * r.a.calls for r in paired), 'of', len(paired))


def show(folder):
    start, rows = read(folder)
    report_window('capture', rows)
    last = [r for r in rows if start < r.end <= start + 24000000]
    report_window('wave150 to +24 s', last)
    for r in sorted(
        (r for r in rows if r.end > start),
        key=lambda r: r.a.whole + r.b.whole if r.mode != 2 else r.b.raw,
        reverse=True,
    )[:3]:
        print('peak', round((r.end - start) / 1e6, 4), r)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    show(parser.parse_args().folder)
