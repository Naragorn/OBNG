"""Inclusive main-thread timings for the Classic [Timed] and native --breakdown stress runs."""

import argparse
import re
from collections import Counter
from pathlib import Path

import combat_report as report

SPIKE = re.compile(r'^Timed spike: step ([\d.]+) ms ending at tick (\d+) - (.*)')
PART = re.compile(r'(\S+) ([\d.]+) ms \((\d+) call')


class Costs:
    def __init__(self):
        self.steps = 0
        self.milliseconds = Counter()
        self.calls = Counter()
        self.locks = Counter()
        self.worst = (0, {})

    def describe(self):
        for name, total in self.milliseconds.most_common():
            print(f'  {name:10s} {total / self.steps:.3f} ms/step, {self.calls[name]} calls')
        if self.worst[0]:
            print('  longest step in ms, with (ms, calls)', self.worst)
        if self.locks:
            print(f'  {self.locks.total() / self.steps:.1f} critical section entries/step')
            for pc, calls in self.locks.most_common(8):
                print(f'  return {pc:#x} {calls / self.steps:.1f}/step {calls / self.locks.total():.2%}')


def add_native(data, count, parts):
    data.steps += int(count)
    for tag in parts:
        key, value = tag.split('=')
        ns, calls = value.split('/')
        data.milliseconds[key] += int(ns) / 1e6
        data.calls[key] += int(calls)


def native(lines, at_ms):
    data = Costs()
    included = set()
    end = None
    for line in lines:
        if not line.startswith('CombatTiming '):
            continue
        _, start, stop, count, lost, *parts = line.split()
        start, stop = int(start), int(stop)
        if start < at_ms + 5000 or stop > at_ms + 15000:
            continue
        if int(lost) or int(count) <= 0 or stop <= start:
            raise ValueError('incomplete timing or lock data')
        if (end is None and start > at_ms + 6200) or (end is not None and end != start):
            raise ValueError('missing or overlapping intervals')
        included.add(start)
        end = stop
        add_native(data, count, parts)
    if end is None or end < at_ms + 13800:
        raise ValueError('incomplete native window')
    for line in lines:
        if line.startswith('CombatLock '):
            _, start, pc, count = line.split()
            if int(start) in included:
                data.locks[int(pc, 16)] += int(count)
    return data


def classic(lines, tick, lo=5, hi=15):
    data = Costs()
    last = 0
    for line in lines:
        match = SPIKE.match(line)
        if not match:
            continue
        stamp = int(match[2])
        if not tick + lo * 10000000 <= stamp < tick + hi * 10000000:
            continue
        if stamp <= last or not line.endswith('),'):
            raise ValueError('bad step timing or truncated parts')
        last = stamp
        step = float(match[1])
        values = {k: (float(ms), int(calls)) for k, ms, calls in PART.findall(match[3])}
        data.steps += 1
        data.milliseconds['step'] += step
        data.calls['step'] += 1
        for key, (ms, calls) in values.items():
            data.milliseconds[key] += ms
            data.calls[key] += calls
        if step > data.worst[0]:
            data.worst = step, values
    if abs(data.milliseconds['step'] - (hi - lo) * 1000) > 250:
        raise ValueError('incomplete Classic window')
    return data


def summarize(folder):
    if (folder / 'Harness.log').exists():
        list(report.native_windows(folder, 'stress'))
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
        for count, at in report.native_starts(log, 'stress').items():
            data = native(lines, (origin + at) * 1000)
            print(count, 'requested,', data.steps, 'steps')
            data.describe()
        return
    list(report.classic_windows(folder, 'stress'))
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {int(n): int(t) for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    for count, tick in marks.items():
        data = classic(lines, tick)
        print(count, 'requested,', data.steps, 'steps')
        data.describe()
    print('Exploratory only, 21-24 seconds after the last wave, after the debug picture')
    classic(lines, marks[150], 21, 24).describe()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
