"""Summarize paired native animation steps and independently sampled critical sections."""

import argparse
from pathlib import Path
from statistics import mean

import combat_report as report


def locks(lines, at):
    begin, end = at + 5000000, at + 15000000
    values = []
    previous = None
    for line in lines:
        if not line.startswith('AnimLock '):
            continue
        lo, hi, *counts = map(int, line.split()[1:])
        if lo < begin or hi > end:
            continue
        if hi <= lo or (previous is not None and lo != previous) or (not values and lo > begin + 1200000):
            raise ValueError('missing or overlapping lock interval')
        if len(counts) != 12 or counts[3] or counts[-1]:
            raise ValueError('invalid comparison data')
        previous = hi
        values.append(counts)
    if not values or previous < end - 1200000:
        raise ValueError('short lock window')
    steps, calls, hits, _, samples, base, enter, leave, slow, _, other, _ = map(sum, zip(*values))
    if not steps or not samples or not calls:
        raise ValueError('no lock samples')
    return {
        'steps': steps,
        'calls': calls / steps,
        'hit_pct': 100 * hits / calls,
        'samples': samples,
        'clock_ns': base / samples,
        'entry_ns': enter / samples,
        'exit_ns': leave / samples,
        'pair_ms': (enter + leave - 2 * base) / samples * calls / steps / 1e6,
        'slow': slow,
        'longest_ns': max(row[9] for row in values),
        'other': other,
    }


def pairs(lines, at):
    start, stop = at + 5000000, at + 15000000
    arms = [], []
    expected = previous = reverse = None
    for line in lines:
        if not line.startswith(('AnimBatch ', 'AnimReverse ')):
            continue
        order = line.startswith('AnimReverse ')
        if reverse is not None and reverse != order:
            raise ValueError('inconsistent step order')
        reverse = order
        index, time, *steps = map(int, line.split()[1:])
        if not steps or len(steps) % 4 or index % 4 != 1 or min(steps) <= 0:
            raise ValueError('invalid step group')
        if previous is not None and (time != previous or index != expected):
            raise ValueError('non-contiguous steps')
        expected = index + len(steps)
        for i in range(0, len(steps), 4):
            a, b, c, d = steps[i : i + 4]
            end = time + a + b + c + d
            if time >= start and end <= stop:
                arms[0].extend((a / 1000, d / 1000))
                arms[1].extend((b / 1000, c / 1000))
            time = end
        previous = time
    if sum(map(sum, arms)) < 9500:
        raise ValueError('short alternating window')
    return arms[::-1] if reverse else arms


def summarize(folder):
    list(report.native_windows(folder, 'stress'))
    log = (folder / 'Harness.log').read_text(errors='replace')
    origin = report.number(log, r'^([\d.]+) in world$')
    lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
    for count, t in report.native_starts(log, 'stress').items():
        at = round((t + origin) * 1e6)
        if any(line.startswith('AnimLock ') for line in lines):
            data = locks(lines, at)
            print(count, ' '.join(f'{k}={v:.4f}' for k, v in data.items()))
        else:
            shared, local = pairs(lines, at)
            for name, arm in (('shared', shared), ('local', local)):
                print(
                    count,
                    name,
                    len(arm),
                    f'mean={mean(arm):.4f}',
                    f'worst={max(arm):.4f}',
                )
            delta = [mean(shared[i : i + 2]) - mean(local[i : i + 2]) for i in range(0, len(local), 2)]
            print(f'paired delta={mean(delta):.4f} ms, local faster in {sum(v > 0 for v in delta)}/{len(delta)}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
