"""One-wave benchmark. Keep the requested spawn count separate from observed combatants."""

import argparse
import csv
import re
from itertools import pairwise
from math import ceil, floor, isfinite
from pathlib import Path
from statistics import mean, median

import combat
import combat_breakdown as breakdown
import combat_report as report


def intervals(lines):
    spans = []
    for line in lines:
        if not line.startswith('Crowd '):
            continue
        lo, hi, first, last, pc, total = map(int, line.split()[1:])
        if not (lo <= hi and 0 < first <= last and 0 <= pc <= total):
            raise ValueError('invalid combat count interval')
        if spans and (first != spans[-1][3] + 1 or lo <= spans[-1][1]):
            raise ValueError('missing or overlapping combat counts')
        spans.append((lo, hi, first, last, pc, total))
    return spans


def coverage(lines, start, end):
    spans = intervals(lines)
    if not spans or spans[0][0] > start or spans[-1][1] < end or start >= end:
        raise ValueError('partial combat counts')
    return {(pc, total) for lo, hi, _, _, pc, total in spans if hi >= start and lo <= end}


def frame_values(rows, start, end):
    selected = []
    for (prev, _, _), (t, ms, world) in pairwise(rows):
        if prev < start - 1e-7 or t > end + 1e-7:
            continue
        if world != 1 or not isfinite(ms) or ms <= 0 or t <= prev or abs((t - prev) * 1000 - ms) > 0.1:
            raise ValueError('invalid or missing frame')
        selected.append(ms)
    if not selected or abs(sum(selected) / 1000 - (end - start)) > 0.25:
        raise ValueError('partial frame window')
    return selected


def distribution(rows, start, end):
    return summary(frame_values(rows, start, end))


def interval_stats(frames, ranges):
    if any(b > c for (_, b), (c, _) in pairwise(ranges)):
        raise ValueError('overlapping ranges')
    return summary([ms for a, b in ranges for ms in frame_values(frames, a, b)])


def summary(selected):
    selected.sort()
    n = len(selected)
    return {
        'frames': n,
        'mean': mean(selected),
        'p95': selected[int(n * 0.95)],
        'p99': selected[int(n * 0.99)],
        'worst': selected[-1],
        'miss60': 100 * sum(v > 1000 / 60 for v in selected) / n,
    }


def on_target(pairs, idle):
    return bool(pairs) and all(0 <= pc <= total == (0 if idle else 50) for pc, total in pairs)


def schedule(log, idle, native):
    expected = []
    marks = {}
    if native:
        origin = report.number(log, r'^([\d.]+) in world$')
        if not re.search(r'^[\d.]+ quit$', log, re.MULTILINE) or 'Compiled script not saved!' in log:
            raise ValueError('incomplete or rejected script')
        if report.number(log, r'GameSetting iNumberActorsInCombatPlayer >> (\d+)') != 200:
            raise ValueError('unexpected combat cap')
        if ('All Combat AI processing is Off' in log) != idle:
            raise ValueError('unexpected AI state')
        commands = re.findall(r'^([\d.]+) console: (.+)$', log, re.MULTILINE)
        expected.append((10, 'KeepRunning 1'))
    else:
        origin = 0
        commands = [
            (t, cmd)
            for cmd, t in re.findall(r'HandScript: console "([^"]+)" handed to the game \(t=([\d.]+)', log)
        ]
        ticks = dict(re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log))
        report.check_classic_play(log, 50)
    hold = sum(cmd == 'player.setangle z 180' for _, cmd in commands) == 2
    for t, mark, items in combat.fifty(idle, hold):
        if len(expected) >= len(commands):
            raise ValueError('missing batch')
        marks[mark] = float(commands[len(expected)][0]) if native else int(ticks[mark]) / 1e7
        if not native and mark in ('ready', 'there'):
            expected.append((t, 'tgm' if mark == 'ready' else 'CloseAllMenus'))
        expected.extend((t, cmd) for cmd in items)
    for (t, cmd), (at, actual) in zip(expected, commands, strict=True):
        if cmd != actual or not t - 0.1 <= float(at) - origin < t + 4:
            raise ValueError(f'unexpected command or timing {actual} at {at}')
    return marks


def windows(marks):
    wave, turn = marks['wave50'], marks['turn']
    if turn < wave + 55 or marks['check50'] < turn + 14:
        raise ValueError('turn or debug display overlaps window')
    result = [('early', wave + 5, wave + 15), ('settled', wave + 44, wave + 54), ('turned', turn + 4, turn + 14)]
    if 'return50' in marks:
        back, reverse = marks['return50'], marks['reverse50']
        if back < turn + 14 or reverse < back + 15 or marks['check50'] < reverse + 14:
            raise ValueError('overlapping late windows')
        result.extend([('late', back + 5, back + 15), ('reverse', reverse + 4, reverse + 14)])
    return result


def exact_spans(counts):
    spans = []
    previous_ok = False
    for a, b, _, total in counts:
        if total == 50:
            if previous_ok and 0 <= a - spans[-1][1] <= 0.05:
                spans[-1] = (spans[-1][0], b)
            else:
                spans.append((a, b))
        previous_ok = total == 50
    return spans


def native_buckets(lines, counts, start, end, data=None):
    """Use complete timing buckets inside a single continuous 50-controller interval."""
    spans = [(a, b) for a, b in exact_spans(counts) if end >= a and b >= start]
    bounds = []
    last = 0
    for line in lines:
        if not line.startswith('CombatTiming '):
            continue
        _, lo, hi, count, lost, *parts = line.split()
        lo, hi = int(lo) / 1000, int(hi) / 1000
        if lo < start or hi > end:
            continue
        if lo < last or hi <= lo or int(lost) or int(count) <= 0:
            raise ValueError('invalid native timing interval')
        last = hi
        if any(a <= lo and hi <= b for a, b in spans):
            if data is not None:
                breakdown.add_native(data, count, parts)
            if bounds and bounds[-1][1] == lo:
                bounds[-1] = (bounds[-1][0], hi)
            else:
                bounds.append((lo, hi))
    return bounds


def exact_slice(frames, counts, start, end):
    """Keep whole frames bracketed by a continuous run of exactly 50 observations."""
    spans = exact_spans(counts)
    if not spans:
        return {}
    values = []
    longest = elapsed = 0.0
    j = 0
    for (prev, _, _), (now, ms, _) in pairwise(frames):
        if prev < start or now > end:
            continue
        while j < len(spans) and prev > spans[j][1]:
            j += 1
        if j == len(spans):
            break
        if prev >= spans[j][0] and now <= spans[j][1]:
            values.append(ms)
            elapsed += ms
            longest = max(longest, elapsed)
        else:
            elapsed = 0.0
    if not values:
        return {}
    return summary(values) | {'longest_s': longest / 1000}


def align_gpu(frames, gpu):
    """Find a unique frame-index offset using the measured CPU durations of both logs."""
    if any(int(b['frame']) != int(a['frame']) + 1 for a, b in pairwise(gpu)):
        raise ValueError('non-contiguous GPU frame IDs')
    cpu = [float(item['cpu_ms']) for item in gpu]
    # Sample distributed rows, then validate the selected offset on each measured window.
    sample = range(16, len(frames) - 16, max(1, len(frames) // 1000))

    def score(shift):
        errors = [abs(frames[i][1] - cpu[i + shift]) for i in sample if 0 <= i + shift < len(cpu)]
        return sum(min(3, e) for e in errors) / len(errors) if len(errors) >= max(1, 0.95 * len(sample)) else 3

    best, second = sorted((score(i), i) for i in range(-128, 129))[:2]
    if best[0] > 0.5 or best[0] + 0.02 >= second[0]:
        raise ValueError(f'unreliable CPU to GPU match {best} {second}')
    return best[1]


def gpu_stats(frames, gpu, start, end, shift):
    indices = [i for i, (t, _, _) in enumerate(frames) if start <= t < end]
    if not indices or indices[0] + shift < 0 or indices[-1] + shift >= len(gpu):
        raise ValueError('GPU coverage')
    matched = [gpu[i + shift] for i in indices]
    mismatch = mean(min(3, abs(frames[i][1] - float(gpu[i + shift]['cpu_ms']))) for i in indices)
    if mismatch > 0.5:
        raise ValueError('GPU window lost synchronization')
    keys = (
        'gpu_ms',
        'gpu_scene',
        'draws',
        'draw_cpu_ms',
        'state_calls',
        'state_cpu_ms',
        'deduped_calls',
        'pipelines_created',
        'shaders_compiled',
        'submit_ms',
        'present_ms',
        'fence_ms',
        'lock_wait_ms',
        'flush_wait_ms',
    )
    return {k: mean(float(row[k]) for row in matched) for k in keys} | {'sync_error': mismatch}


def frame_origin(raw, phases):
    """ProfMark(8) ends the work measured by the next FrameStats call, before HarnessTick."""
    i = next(k for k, row in enumerate(raw) if row['in_world'] == '1')
    j = next(k for k, row in enumerate(phases) if row['in_world'] == '1')
    if not 0 <= (len(phases) - j) - (len(raw) - i) <= 1:
        raise ValueError('incomplete native clocks')
    offsets = [float(p['t_ms']) - float(r['t_ms']) for p, r in zip(phases[j:], raw[i:])]
    origin = median(offsets)
    if any(not isfinite(t) or abs(t - origin) > 2 for t in offsets):
        raise ValueError('native clocks lost synchronization')
    return origin / 1000


def native_data(folder, idle):
    log = (folder / 'Harness.log').read_text(errors='replace')
    marks = schedule(log, idle, True)
    with (folder / 'FPSFrames.csv').open() as stream:
        raw = list(csv.DictReader(stream))
    with (folder / 'FPSPhases.csv').open() as stream:
        phases = list(csv.DictReader(stream))
    offset = frame_origin(raw, phases)
    frames = [(float(r['t_ms']) / 1000 + offset, float(r['frame_ms']), int(r['in_world'])) for r in raw]
    lines = (folder / 'stdout.log').read_text(errors='replace').splitlines()
    if any('VK_ERROR_DEVICE_LOST' in line for line in lines):
        raise ValueError('device lost')
    counts = [(t, t, int(r['pc']), int(r['total'])) for r, (t, _, _) in zip(raw, frames, strict=True)]
    gpu = None
    if (folder / 'VkProfile.csv').exists():
        with (folder / 'VkProfile.csv').open() as stream:
            gpu = list(csv.DictReader(stream))
        shift = align_gpu(frames, gpu)
    for title, start, end in windows(marks):
        pairs = {
            (int(r['pc']), int(r['total'])) for r, (t, _, _) in zip(raw, frames, strict=True) if start <= t <= end
        }
        stats = distribution(frames, start, end)
        data = [r for r in phases if start <= float(r['t_ms']) / 1000 < end]
        if abs(len(data) - stats['frames']) > 4 or any(r['in_world'] != '1' for r in data):
            raise ValueError('phase coverage mismatch')
        times = {key: mean(float(row[key]) for row in data) for key in list(data[0])[2:]}
        cost = None
        check = []
        if any(s.startswith('CombatTiming ') for s in lines):
            cost = breakdown.native(lines, (start - 5) * 1000)
            exact_cost = breakdown.Costs()
            check = native_buckets(lines, counts, start, end, exact_cost)
            if check:
                timing = interval_stats(frames, check)
                times.update({f'bucket_{k}': v for k, v in timing.items()})
                parts = [r for r in data if any(a <= float(r['t_ms']) / 1000 < b for a, b in check)]
                if abs(len(parts) - exact_cost.steps) > len(check):
                    raise ValueError('incomplete exact phases')
                times.update({f'bucket_{k}': mean(float(row[k]) for row in parts) for k in list(parts[0])[2:]})
                times['exact_steps'] = exact_cost.steps
                times['exact_updates'] = exact_cost.calls['combat']
                times.update(
                    {f'exact_{tag}': value / exact_cost.steps for tag, value in exact_cost.milliseconds.items()}
                )
        if gpu:
            times |= gpu_stats(frames, gpu, start, end, shift)
            if len(check) == 1:
                group = gpu_stats(frames, gpu, *check[0], shift)
                times.update({f'bucket_{k}': v for k, v in group.items()})
        yield title, pairs, stats, times, cost, exact_slice(frames, counts, start, end)


def classic_parts(cost):
    """Only subtract separate OnIdle branches. DrawWorld contains NiDrawScene."""
    roots = ('swap', 'process', 'scripts', 'cellanim', 'anim', 'sound', 'effects')
    ms = cost.milliseconds
    if not cost.steps or any(k not in ms for k in (*roots, 'step', 'draw', 'present')):
        raise ValueError('incomplete Classic parent timers')
    return {
        'step_other': (ms['step'] - sum(ms[k] for k in roots)) / cost.steps,
        'swap_other': (ms['swap'] - ms['draw'] - ms['present']) / cost.steps,
        'combat_updates': cost.calls['combat'] / cost.steps,
        'longest_step': cost.worst[0],
    }


def classic_exact(lines, frames, counts, start, end):
    """Keep the longest continuous interval of at least one second, rounded inwards."""
    ranges = [(ceil(max(a, start) * 10), floor(min(b, end) * 10)) for a, b in exact_spans(counts)]
    lo, hi = max(ranges, key=lambda span: span[1] - span[0], default=(0, 0))
    if hi - lo < 10:
        return {}
    cost = breakdown.classic(lines, lo * 1000000, 0, (hi - lo) / 10)
    stats = distribution(frames, lo / 10, hi / 10)
    return {
        'exact_start': lo / 10,
        'exact_end': hi / 10,
        'exact_steps': cost.steps,
        'exact_updates': cost.calls['combat'],
        **{f'bucket_{key}': value for key, value in stats.items()},
        **{f'exact_{key}': value / cost.steps for key, value in cost.milliseconds.items()},
    }


def classic_data(folder, idle):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    report.flat_status((folder / 'summary.md').read_text(), log)
    marks = schedule(log, idle, False)
    (path,) = (folder / 'mangohud').glob('Oblivion_*[0-9].csv')
    base = report.capture_start(folder, report.mangohud.start_of(path.name))
    offset = float((folder / 'clock.txt').read_text()) - base
    frames = [(t - offset, ms, 1) for t, ms in report.mangohud.rows(path.read_text())]
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    counts = [(a / 1e7, b / 1e7, pc, tot) for a, b, _, _, pc, tot in intervals(lines)]
    timed = any(s.startswith('Timed spike: step ') for s in lines)
    for title, start, end in windows(marks):
        pairs = coverage(lines, round(start * 1e7), round(end * 1e7))
        stats = distribution(frames, start, end)
        cost = None
        times = {}
        if timed:
            cost = breakdown.classic(lines, round(start * 1e7), 0, end - start)
            times = classic_parts(cost) | classic_exact(lines, frames, counts, start, end)
        yield title, pairs, stats, times, cost, exact_slice(frames, counts, start, end)


def show(folder, idle):
    read = native_data if (folder / 'Harness.log').exists() else classic_data
    for name, pairs, stats, times, cost, exact in read(folder, idle):
        ranges = [f'{min(v)}..{max(v)}' for v in zip(*pairs)]
        print(name, 'exact' if on_target(pairs, idle) else 'control', *ranges)
        print(' '.join(f'{key}={value:.3f}' for key, value in (stats | times).items()))
        if exact:
            print('50 only', ' '.join(f'{key}={value:.3f}' for key, value in exact.items()))
        if cost:
            print(' '.join(f'{k}={v / cost.steps:.3f}' for k, v in cost.milliseconds.most_common()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--idle', action='store_true')
    args = parser.parse_args()
    show(args.folder, args.idle)
