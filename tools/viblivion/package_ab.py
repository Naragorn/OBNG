"""Compare two plugin packages over fifty-hold runs with the census (step-tail.sh --census), in execution order."""

import argparse
import re
from pathlib import Path

import beside
import combat_fifty as fifty
import combat_report as report


def dll(folder):
    return re.search(r'OBNG\.dll \(([0-9a-f]{16})\) put into', (folder / 'summary.md').read_text())[1]


def crowd(lines, start, end):
    """Mean number of active combat controllers, weighted by time."""
    parts = [
        (min(hi / 1e7, end) - max(lo / 1e7, start), pc, total)
        for lo, hi, _, _, pc, total in fifty.intervals(lines)
        if hi / 1e7 > start and lo / 1e7 < end
    ]
    whole = sum(t for t, _, _ in parts)
    return sum(t * pc for t, pc, _ in parts) / whole, sum(t * n for t, _, n in parts) / whole


def load(folder):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    report.flat_status((folder / 'summary.md').read_text(), log)
    report.check_classic_play(log, 50)
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    (path,) = (folder / 'mangohud').glob('Oblivion_*[0-9].csv')
    offset = float((folder / 'clock.txt').read_text()) - report.capture_start(folder, report.mangohud.start_of(path.name))
    frames = [(t - offset, ms, 1) for t, ms in report.mangohud.rows(path.read_text())]
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    found = beside.bursts((folder / 'mangohud/beside.txt').read_text().splitlines())

    def quiet(start, end):
        return [ms for t, ms, _ in frames if start < t - ms / 1000 and t < end and not beside.disturbed(found, t - ms / 1000, t)]

    return {
        name: (fifty.frame_values(frames, start, end), quiet(start, end), crowd(lines, start, end))
        for name, start, end in fifty.windows(marks)
    }


def show(folders):
    runs = [(dll(f), f, load(f)) for f in folders]
    first = runs[0][0]
    if len({d for d, _, _ in runs}) != 2:
        raise ValueError('need runs of exactly two builds')
    totals = {}
    for name in runs[0][2]:
        print(f'\n{name}')
        pooled = {}
        for build, folder, windows in runs:
            values, calm, (pc, total) = windows[name]
            side = 'A' if build == first else 'B'
            print(f'  {side} {folder.name[9:15]} fighting player {pc:.1f} all {total:.1f}')
            for kind, group in (('all', values), ('undisturbed', calm)):
                pooled.setdefault((side, kind), []).extend(group)
                totals.setdefault((side, kind), []).extend(group)
                if group:
                    print(f'    {kind:12s}', ' '.join(f'{k}={v:.2f}' for k, v in fifty.summary(list(group)).items()))
        compare(pooled)
    print('\nall windows')
    compare(totals)


def compare(pooled):
    for kind in ('all', 'undisturbed'):
        if not (pooled['A', kind] and pooled['B', kind]):
            continue
        a, b = (fifty.summary(list(pooled[side, kind])) for side in 'AB')
        print(f'  {kind:12s} mean {a["mean"]:.2f} -> {b["mean"]:.2f} ms ({100 * (b["mean"] / a["mean"] - 1):+.1f}%)', end='')
        print(f', p99 {a["p99"]:.2f} -> {b["p99"]:.2f}, worst {a["worst"]:.2f} -> {b["worst"]:.2f}', end='')
        print(f', over 1/60 s {a["miss60"]:.1f} -> {b["miss60"]:.1f}%')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    show([f.resolve() for f in parser.parse_args().folders])
