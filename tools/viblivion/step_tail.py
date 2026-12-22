"""Split the slow steps of a timed fifty-hold fight into exclusive parts and compare them with its typical steps."""

import argparse
import re
from pathlib import Path
from statistics import mean, median

import combat_breakdown as breakdown
import combat_fifty as fifty

# Timed name to its innermost timed parent in a step (combat-fifty.md, "Repeat the experiment").
PARENT = {
    'swap': 'step', 'process': 'step', 'scripts': 'step', 'cellanim': 'step', 'anim': 'step', 'sound': 'step',
    'effects': 'step', 'draw': 'swap', 'present': 'swap', 'high': 'process', 'skeleton': 'high', 'detect': 'high',
    'combat': 'high', 'move': 'high',
}  # fmt: skip


def steps(lines, start, end):
    """Return (end seconds, whole ms, inclusive ms per part) for every complete step inside the interval."""
    rows = []
    for line in lines:
        match = breakdown.SPIKE.match(line)
        if not match:
            continue
        at, ms = int(match[2]) / 1e7, float(match[1])
        if at - ms / 1000 < start or at > end:
            continue
        if not line.endswith('),'):
            raise ValueError('truncated step')
        rows.append((at, ms, {k: float(v) for k, v, _ in breakdown.PART.findall(match[3])}))
    if not rows or abs(sum(ms for _, ms, _ in rows) / 1000 - (end - start)) > 0.25:
        raise ValueError('incomplete steps')
    return rows


def exclusive(ms, parts):
    own = {'step': ms} | {k: parts.get(k, 0.0) for k in PARENT}
    for child, parent in PARENT.items():
        own[parent] -= parts.get(child, 0.0)
    return own


def split(rows, slowest):
    """Typical steps are the middle half by length, slow ones the given share at the top."""
    ordered = sorted(rows, key=lambda row: row[1])
    n = len(ordered)
    return ordered[n // 4 : n - n // 4], ordered[n - max(1, round(n * slowest)) :]


def show(folder, slowest):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    spans = fifty.exact_spans([(a / 1e7, b / 1e7, pc, n) for a, b, _, _, pc, n in fifty.intervals(lines)])
    for title, first, last in (('0', 'return50', 'reverse50'), ('180', 'reverse50', 'check50')):
        ranges = [(max(a, marks[first] + 1), min(b, marks[last])) for a, b in spans]
        ranges = [(a, b) for a, b in ranges if b - a >= 1]
        rows = [row for a, b in ranges for row in steps(lines, a, b)]
        if not rows:
            print(f'{title} degrees, never 50 for a second')
            continue
        typical, slow = split(rows, slowest)
        whole = [ms for _, ms, _ in rows]
        over = 100 * mean(ms > 1000 / 60 for ms in whole)
        print(
            f'\n{title} degrees, {len(rows)} steps in {len(ranges)} spans, mean {mean(whole):.3f} median '
            f'{median(whole):.3f} worst {max(whole):.3f} ms, {over:.1f}% over 1/60 s'
        )
        a, b = ([exclusive(ms, parts) for _, ms, parts in group] for group in (typical, slow))
        print(f'  exclusive ms      typical   slowest {slowest:.0%}  difference')
        gains = {k: (mean(r[k] for r in a), mean(r[k] for r in b)) for k in a[0]}
        for key, (x, y) in sorted(gains.items(), key=lambda item: item[1][0] - item[1][1]):
            print(f'  {key:12s} {x:12.3f} {y:12.3f} {y - x:+12.3f}')
        for at, ms, parts in sorted(slow, key=lambda row: -row[1])[:8]:
            own = exclusive(ms, parts)
            top = sorted(own, key=lambda k: gains[k][0] - own[k])[:4]
            print(f'  {at:.3f} s {ms:.2f} ms', ' '.join(f'{k}={own[k]:.2f}({own[k] - gains[k][0]:+.2f})' for k in top))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--slowest', type=float, default=0.05)
    args = parser.parse_args()
    show(args.folder, args.slowest)
