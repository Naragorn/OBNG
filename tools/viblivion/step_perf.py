"""Join step-perf.sh's samples to the timed steps of the same run: is a slow step more work or slower work?"""

import argparse
import re
import subprocess
from bisect import bisect_right
from collections import Counter
from pathlib import Path
from statistics import mean

import combat_fifty as fifty
import step_tail

SAMPLE = re.compile(r'^\s*(\d+) \[(\d+)\]\s+([\d.]+):\s+(\d+)\s+(\S.*?):\s*$')
KEYS = ('cpu-cycles', 'instructions', 'dram_io_near')


def samples(path):
    text = subprocess.run(
        ['perf', 'script', '--ns', '-i', path, '-F', 'tid,cpu,time,event,period'],
        capture_output=True, text=True, check=True,
    ).stdout  # fmt: skip
    for line in text.splitlines():
        match = SAMPLE.match(line)
        if match:
            yield int(match[1]), int(match[2]), float(match[3]), int(match[4]), match[5]


def correlation(x, y):
    a, b = mean(x), mean(y)
    down = (sum((v - a) ** 2 for v in x) * sum((v - b) ** 2 for v in y)) ** 0.5
    return sum((v - a) * (w - b) for v, w in zip(x, y, strict=True)) / down if down else 0.0


def show(folder, perf):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    main = list(samples(perf / 'main.data'))
    everyone = list(samples(perf / 'all.data'))
    tid = main[0][0]
    spans = fifty.exact_spans([(a / 1e7, b / 1e7, pc, n) for a, b, _, _, pc, n in fifty.intervals(lines)])
    for title, first, last in (('0', 'return50', 'reverse50'), ('180', 'reverse50', 'check50')):
        ranges = [(max(a, marks[first] + 1, main[0][2]), min(b, marks[last], main[-1][2])) for a, b in spans]
        rows = [r for a, b in ranges if b - a >= 1 for r in step_tail.steps(lines, a, b)]
        if not rows:
            print(f'{title} degrees, never 50 for a second')
            continue
        ends = [at for at, _, _ in rows]
        cells = [Counter() for _ in rows]
        cpus = [Counter() for _ in rows]

        def step_of(t):
            i = bisect_right(ends, t)
            return i if i < len(rows) and t >= ends[i] - rows[i][1] / 1000 else None

        for _, cpu, t, period, event in main:
            i = step_of(t)
            if i is not None:
                key = next(k for k in KEYS if k in event)
                cells[i][key] += period
                if key == 'cpu-cycles':
                    cpus[i][cpu] += 1
        for other, cpu, t, period, _ in everyone:
            i = step_of(t)
            if i is not None and other != tid:
                cells[i]['others'] += period
                if cpus[i] and cpu % 8 == cpus[i].most_common(1)[0][0] % 8:
                    cells[i]['sibling'] += period
        table = []
        for (_, ms, _), c, where in zip(rows, cells, cpus, strict=True):
            table.append({
                'ms': ms, 'Mcycles': c['cpu-cycles'] / 1e6, 'Minstr': c['instructions'] / 1e6,
                'IPC': c['instructions'] / max(1, c['cpu-cycles']), 'GHz user': c['cpu-cycles'] / ms / 1e6,
                'k DRAM loads': c['dram_io_near'] / 1e3, 'others Mcyc/ms': c['others'] / 1e6 / ms,
                'sibling Mcyc/ms': c['sibling'] / 1e6 / ms, 'CPUs used': len(where),
            })  # fmt: skip
        table.sort(key=lambda r: r['ms'])
        n = len(table)
        middle, slow = table[n // 4 : n - n // 4], table[-max(1, n // 20) :]
        print(f'\n{title} degrees, {n} steps, {100 * mean(r["ms"] > 1000 / 60 for r in table):.1f}% over 1/60 s')
        print(f'  {"":16s} {"typical":>9s} {"slow 5%":>9s} {"ratio":>7s} {"corr ms":>8s}')
        for key in table[0]:
            a, b = mean(r[key] for r in middle), mean(r[key] for r in slow)
            c = correlation([r['ms'] for r in table], [r[key] for r in table])
            print(f'  {key:16s} {a:9.3f} {b:9.3f} {b / a if a else 0:7.2f} {c:8.2f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('perf', type=Path)
    args = parser.parse_args()
    show(args.folder, args.perf)
