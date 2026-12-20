"""Main-thread sampled user cycles per frame. Compare the first and final Gold Road waves."""

import argparse
import bisect
import csv
import re
import subprocess
from itertools import pairwise
from pathlib import Path

import combat_report as report

ROOT = Path(__file__).resolve().parents[2]


class Symbols:
    def __init__(self, ranges):
        self.ranges = sorted(ranges)
        self.starts = [start for start, _, _ in self.ranges]

    def find(self, address):
        i = bisect.bisect_right(self.starts, address) - 1
        if i < 0:
            return None
        start, size, name = self.ranges[i]
        return name if address < start + size else None


def load_bias(lines, build_id, text):
    pattern = rf'PERF_RECORD_MMAP2 .*?\[(0x\w+)\(0x\w+\) @ 0x\w+ <{build_id}>\]: r-xp .*/Oblivion$'
    for row in lines:
        if match := re.search(pattern, row):
            return int(match[1], 16) - text
    raise ValueError('missing or mismatched native executable mapping')


def native_symbols(exe, lines):
    headers = subprocess.check_output(['readelf', '-lnW', exe], text=True)
    identity = re.search(r'Build ID: (\w+)', headers)[1]
    text = re.search(r'LOAD\s+0x\w+\s+(0x\w+).* R E ', headers)[1]
    bias = load_bias(lines, identity, int(text, 16) & ~4095)
    symbols = subprocess.check_output(['nm', '-CS', exe], text=True, errors='replace')
    ranges = []
    for line in symbols.splitlines():
        if match := re.match(r'^(\w+) (\w+) [tTwW] (.+)$', line):
            ranges.append((int(match[1], 16), int(match[2], 16), match[3].split('(')[0]))
    return Symbols(ranges), bias


def classic_symbols():
    # Starts are labels, not exact sizes. Split at every additional local export
    # and keep the address on every bucket for disassembly checks.
    with (ROOT / 're/symbols/tes4decomp.csv').open() as stream:
        names = {int(r['address'], 16): r['name'] for r in csv.DictReader(stream) if r['kind'] == 'function'}
    starts = set(names) | {int(f.stem, 16) for f in (ROOT / 're/export/rea-all/functions').glob('0x*.c')}
    ordered = sorted(addr for addr in starts if 0x401000 <= addr < 0xA20000)
    ranges = [(a, min(b - a, 0x2000), f'0x{a:08X} {names.get(a, "?")}') for a, b in pairwise(ordered)]
    return Symbols(ranges)


def profile(lines, starts, symbols, bias):
    def relabel():
        for line in lines:
            if not line.strip() or 'PERF_RECORD_' in line:
                continue
            ids, time, period, ip, original = line.split(maxsplit=4)
            symbol = symbols.find(int(ip, 16) - bias)
            if original.endswith('/Oblivion)'):
                original = '[unknown]'  # The runner replaces this executable on every launch.
            yield f'{ids} {time} {period} {ip} {symbol or original}'

    return report.main_samples(relabel(), starts)


def growth(base, before_frames, busy, after_frames):
    added = {
        label: busy.get(label, 0) / after_frames - base.get(label, 0) / before_frames
        for label in sorted(base.keys() | busy.keys())
    }
    return sorted(added.items(), key=lambda item: -item[1])


def summarize(folder, mode, exe, limit):
    command = [
        'perf',
        'script',
        '-G',
        '--show-mmap-events',
        '-i',
        folder / 'perf.data',
        '-F',
        'pid,tid,time,period,ip,sym,dso',
    ]
    lines = subprocess.check_output(command, text=True, errors='replace').splitlines()
    if (folder / 'Harness.log').exists():
        log = (folder / 'Harness.log').read_text(errors='replace')
        origin = report.number(log, r'^([\d.]+) in world$')
        starts = {n: origin + t for n, t in report.native_starts(log, mode).items()}
        windows = report.native_windows(folder, mode)
        symbols, bias = native_symbols(exe, lines)
    else:
        log = (folder / 'OBVR.log').read_text(errors='replace')
        starts = {int(n): int(t) / 1e7 for n, t in re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)}
        windows = report.classic_windows(folder, mode)
        symbols, bias = classic_symbols(), 0
    frames = {n: stats[0] for n, stats, _ in windows}
    waves = profile(lines, starts, symbols, bias)
    for count, (samples, events) in waves.items():
        print(f'{count} requested, {samples} samples, {events.total() / frames[count] / 1e6:.3f} M cycles/frame')
    base, busy = waves[10][1], waves[150][1]
    print('share150% Mcycles/frame10 Mcycles/frame150 added_Mcycles/frame symbol')
    for name, delta in growth(base, frames[10], busy, frames[150])[:limit]:
        print(
            f'{busy[name] * 100 / busy.total():.2f} {base[name] / frames[10] / 1e6:.3f} '
            f'{busy[name] / frames[150] / 1e6:.3f} {delta / 1e6:.3f} {name}'
        )


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('mode', choices=['default', 'idle', 'stress'])
    parser.add_argument('--exe', type=Path, default=ROOT / 'artifacts/combat/OblivionCacheProbe')
    parser.add_argument('--limit', type=int, default=25)
    args = parser.parse_args()
    summarize(args.folder, args.mode, args.exe, args.limit)
