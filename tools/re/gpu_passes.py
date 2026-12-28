"""Read the top pass lists issued by GpuPassTimer, weighted by readbacks.

These are intervals between query stamps, including any GPU stalls.
A sample begins at 0x004073D0. In stereo a sample may cover one eye.
Readback can lag submission. Marks bound complete summary windows,
not the submission times of individual queries. Only visible entries
of each top twenty contribute, including repeats across finishes.
"""
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
import math
import re


PREFIX = 'Probe: GPU passes - '
TICK = re.compile(r'Log: summary at tick (\d+)')
MARK = re.compile(r'HandScript: mark (\S+) .*?tick (\d+)\)')
COUNTS = re.compile(r'(\d+) frames read back \((\d+) lost, (\d+) disjoint\).*?'
                    r'first stamp to the last ([\d.]+); actor shadows ([\d.]+); image space ([\d.]+);')
TARGET = re.compile(r'#0 [\d.]+ \([^;]*?target (\d+x\d+)\)')
ENTRY = re.compile(r' #(\d+)/(\d+) ([\d.]+) \(([^,;]*), ([\d.]+)\);')
DROPPED = re.compile(r'(\d+) list spans not kept')


def plugin_log(run):
    folder = Path(run)
    paths = [folder / 'plugin-logs' / 'OBNG.log', folder / 'OBNG.log']
    return next((p for p in paths if p.is_file()), paths[-1])


def bounds(run, start, end, settle):
    if not start or not end or not math.isfinite(settle) or settle < 0:
        raise ValueError('pass lists require both marks and a nonnegative settling time')
    log = (Path(run) / 'OBVR.log').read_text(errors='replace')
    marks = MARK.findall(log)
    def unique(name):
        ticks = [int(t) for m, t in marks if m == name]
        if len(ticks) != 1:
            raise ValueError(f'expected one mark named {name}')
        return ticks[0]
    lo, hi = unique(start) + round(settle * 10_000_000), unique(end)
    if lo >= hi:
        raise ValueError('empty or reversed window')
    return lo, hi


@dataclass
class Totals:
    windows: int = 0
    ready: int = 0
    lost: int = 0
    disjoint: int = 0
    dropped: int = 0
    elapsed: float = 0.
    shadows: float = 0.
    image: float = 0.
    targets: Counter = field(default_factory=Counter)
    times: Counter = field(default_factory=Counter)
    records: Counter = field(default_factory=Counter)
    visible: Counter = field(default_factory=Counter)

    def add(self, match, line):
        n = int(match[1])
        self.windows += 1
        self.ready += n
        self.lost += int(match[2])
        self.disjoint += int(match[3])
        self.elapsed += n * float(match[4])
        self.shadows += n * float(match[5])
        self.image += n * float(match[6])
        target = TARGET.search(line)
        if n:
            self.targets[target[1] if target else 'unknown'] += n
        return n

    def lists(self, line, n):
        _, sep, rest = line.partition('records a frame):')
        if not sep or ENTRY.sub('', rest).strip():
            raise ValueError('unrecognized or truncated top pass list')
        seen, keys = set(), set()
        for finish, number, ms, shader, records in ENTRY.findall(rest):
            key = number, shader
            if (finish, number) in seen:
                raise ValueError('duplicate finish and pass')
            seen.add((finish, number))
            keys.add(key)
            self.times[key] += n * float(ms)
            self.records[key] += n * float(records)
        if not n and seen:
            raise ValueError('pass entries without a completed sample')
        self.visible.update(keys)


def read_lists(lines, lo, hi):
    totals = Totals()
    tick = None
    inside = have = False
    pending = None
    for line in lines:
        if m := TICK.search(line):
            if pending is not None or (inside and not have):
                raise ValueError('missing GPU summary or top list')
            end = int(m[1])
            if tick is not None and end <= tick:
                raise ValueError('non-monotone summary clock')
            inside = tick is not None and lo <= tick and end <= hi
            tick, have = end, False
            continue
        if not inside or PREFIX not in line:
            continue
        text = line.partition(PREFIX)[2]
        if m := COUNTS.match(text):
            if have:
                raise ValueError('multiple GPU summaries for one tick')
            pending = totals.add(m, text)
            have = True
        elif text.startswith('the largest pass lists'):
            if pending is None:
                raise ValueError('top list without a GPU summary')
            totals.lists(text, pending)
            pending = None
        elif m := DROPPED.match(text):
            totals.dropped += int(m[1])
    if pending is not None or (inside and not have):
        raise ValueError('incomplete final GPU summary')
    if not totals.windows:
        raise ValueError('no complete GPU windows')
    return totals


def report(run, start, end, settle):
    lo, hi = bounds(run, start, end, settle)
    with plugin_log(run).open(errors='replace') as log:
        t = read_lists(log, lo, hi)
    n = t.ready
    print(f'{Path(run).name}  {t.windows} windows  {n} ready  {t.lost} lost  '
          f'{t.disjoint} disjoint  {t.dropped} omitted list spans  targets {dict(t.targets)}')
    if not n:
        raise ValueError('no ready samples')
    print(f'  ms per ready sample  span {t.elapsed/n:.3f}  actor shadows {t.shadows/n:.3f}  '
          f'image space {t.image/n:.3f}')
    print('  Visible top lists only, summed across finishes')
    for key, elapsed in t.times.most_common(20):
        print(f'  {key[0]:>4} {key[1]:<26} {elapsed/n:7.3f} ms  '
              f'{t.records[key]/n:7.1f} records  in {t.visible[key]}/{t.windows} windows')
    return (t.lost == t.disjoint == t.dropped == 0 and
            len(t.targets) == 1 and 'unknown' not in t.targets)
