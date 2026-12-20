"""Report a flat Gold Road run. Inspect the checkpoint pictures for actual combat counts."""

import argparse
import csv
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path
from statistics import mean

import combat

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'release'))
import mangohud


def number(log, pattern):
    match = re.search(pattern, log, re.MULTILINE)
    if not match:
        raise ValueError(f'missing log field {pattern}')
    return float(match.group(1))


def native_starts(log, mode):
    if 'Compiled script not saved!' in log or not re.search(r'^[\d.]+ quit$', log, re.MULTILINE):
        raise ValueError('console error or incomplete native run')
    origin = number(log, r'^([\d.]+) in world$')
    cap = number(log, r'GameSetting iNumberActorsInCombatPlayer >> (\d+)')
    if cap != (200 if combat.scenario(mode)[1] else 10):
        raise ValueError(f'unexpected player combat limit {cap}')
    if ('All Combat AI processing is Off' in log) != (mode == 'idle'):
        raise ValueError('combat AI setting does not match mode')
    expected = combat.native(*combat.scenario(mode)).split(';')
    commands = re.findall(r'^[\d.]+ console: (.+)$', log, re.MULTILINE)
    if commands != [line.split(':', 1)[1] for line in expected]:
        raise ValueError('unexpected console schedule')
    records = re.findall(r'^([\d.]+) console: (player\.placeatme .*?)$', log, re.MULTILINE)
    return wave_starts([(float(t) - origin, cmd) for t, cmd in records], guards=combat.scenario(mode)[2])


def wave_starts(records, *, guards=False):
    starts = {}
    pos = 0
    for scheduled, mark, lines in combat.events(False, guards=guards):
        if not mark.startswith('wave'):
            continue
        batch = records[pos : pos + len(lines)]
        if [cmd for _, cmd in batch] != lines:
            raise ValueError(f'wrong commands at {mark}')
        if any(not scheduled - 0.1 <= t < scheduled + 4 for t, _ in batch):
            raise ValueError(f'late batch at {mark}')
        starts[int(mark[4:])] = batch[0][0]
        pos += len(lines)
    if pos != len(records):
        raise ValueError('extra spawn commands')
    return starts


def flat_status(summary, log):
    if 'Render.Enabled=0 GameFrame=1 Stereo=none' not in log or 'HandScript: finished' not in log:
        raise ValueError('incomplete or non-flat Classic run')
    if 'Problems:' in summary:
        problems = summary.split('Problems:', 1)[1].split('Notes:', 1)[0].strip().splitlines()
        if len(problems) == 1 and problems[0].startswith("- the stand-in's headset is not the one asked for"):
            return 'OBVR FAIL: headset check in flat mode. Timings only.'
        raise ValueError(problems)
    if ' - PASS' not in summary:
        raise ValueError('unknown harness result')
    return 'OBVR PASS'


def capture_start(folder, filename_second):
    # Use the original file's creation time. The copy starts after the game exits.
    start = float((folder / 'mangohud-start.txt').read_text())
    if not filename_second <= start < filename_second + 1:
        raise ValueError('MangoHud creation time does not match log')
    return start


def check_classic_play(log, count):
    start = log.index(f'HandScript: mark wave{count} ')
    stop = log.index(f'HandScript: mark check{count} ', start)
    if 'Menu pause:' in log[start:stop]:
        raise ValueError(f'menu transition during wave {count}')
    for pos in (start, stop):
        state = log[pos:].split('HandScript: mark ', 2)[1]
        if not re.search(r'^FlyCam: .*menu mode 0, menu up 0,', state, re.MULTILINE):
            raise ValueError(f'missing playable checkpoint at wave {count}')


def check_classic_commands(log, mode):
    observed = re.findall(r'HandScript: console "([^"]+)" handed to the game \(t=([\d.]+)', log)
    expected = []
    for _, mark, lines in combat.events(*combat.scenario(mode)):
        if mark == 'ready':
            expected.append('tgm')
        elif mark == 'there':
            expected.append('CloseAllMenus')
        expected.extend(lines)
    if [cmd for cmd, _ in observed] != expected:
        raise ValueError('unexpected Classic console schedule')
    wave_starts(
        [(float(t), cmd) for cmd, t in observed if cmd.startswith('player.placeatme')], guards=combat.scenario(mode)[2]
    )


def classic_capture(folder, mode):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    status = flat_status((folder / 'summary.md').read_text(), log)
    print(status, file=sys.stderr)
    check_classic_commands(log, mode)
    (path,) = (folder / 'mangohud').glob('Oblivion_*[0-9].csv')
    base = capture_start(folder, mangohud.start_of(path.name))
    frames = [(t, ms, 1) for t, ms in mangohud.rows(path.read_text())]
    offset = float((folder / 'clock.txt').read_text())
    marks = {name: int(t) / 1e7 + offset for name, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    return log, frames, {name: at - base for name, at in marks.items()}


def classic_windows(folder, mode, *, capture=None, covering=None):
    log, frames, marks = capture if capture is not None else classic_capture(folder, mode)
    print('Read counts from check pictures.', file=sys.stderr)
    for count in combat.COUNTS:
        check_classic_play(log, count)
        at = marks[f'wave{count}']
        if marks[f'check{count}'] - at < 15.5:
            raise ValueError('debug text overlaps measurement')
        if covering is None:
            stats = combat.summary(frames, at + 5, at + 15)
        else:
            stats = covering(frames, at + 5, at + 15, marks[f'check{count}'])
        yield count, stats, ''


def phase_details(phases, start, end, frame_count):
    rows = [r for r in phases if start <= float(r['t_ms']) / 1000 < end]
    # The phase and frame loggers sample opposite sides of the frame boundary.
    if not rows or abs(len(rows) - frame_count) > 2 or any(r['in_world'] != '1' for r in rows):
        raise ValueError('phase coverage does not match the frame window')
    return [f'{key}={mean(float(r[key]) for r in rows):.3f}' for key in ('ai', 'anim', 'render')]


def native_windows(folder, mode):
    output = folder / 'stdout.log'
    if output.exists():
        with output.open('rb') as lines:
            if any(b'VK_ERROR_DEVICE_LOST' in line for line in lines):
                raise ValueError('discarding capture after Vulkan device loss')
    log = (folder / 'Harness.log').read_text(errors='replace')
    starts = native_starts(log, mode)
    with (folder / 'FPSFrames.csv').open() as stream:
        frames = list(csv.DictReader(stream))
    with (folder / 'FPSPhases.csv').open() as stream:
        phases = list(csv.DictReader(stream))
    origin = next(float(f['t_ms']) for f in frames if f['in_world'] == '1')
    data = [((float(f['t_ms']) - origin) / 1000, float(f['frame_ms']), int(f['in_world'])) for f in frames]
    for count, at in starts.items():
        stats = combat.summary(data, at + 5, at + 15)
        details = []
        if 'pc' in frames[0]:
            sample = [f for f, (t, _, _) in zip(frames, data) if at + 5 <= t < at + 15]
            for key in ('pc', 'total'):
                values = [int(f[key]) for f in sample]
                details.append(f'{key}={min(values)}..{max(values)}')
        wall = number(log, r'^([\d.]+) in world$') + at
        details.extend(phase_details(phases, wall + 5, wall + 15, stats[0]))
        yield count, stats, ' '.join(details)


def main_samples(lines, starts):
    """Weight main-thread self samples by period, including unresolved samples."""
    samples = Counter()
    periods = {count: Counter() for count in starts}
    for line in lines:
        if not line.strip():
            continue
        ids, timestamp, weight, _, label = line.split(maxsplit=4)
        pid, tid = ids.split('/')
        if pid != tid:
            continue
        t = float(timestamp.rstrip(':'))
        for count, start in starts.items():
            if start + 5 <= t < start + 15:
                symbol = label.strip().rsplit(' (', 1)[0].split('(', 1)[0]
                periods[count][symbol] += int(weight)
                samples[count] += 1
                break
    if any(not events.total() for events in periods.values()):
        raise ValueError('missing main-thread samples')
    return {count: (samples[count], events) for count, events in periods.items()}


def show_profile(folder, mode):
    log = (folder / 'Harness.log').read_text(errors='replace')
    origin = number(log, r'^([\d.]+) in world$')
    starts = {n: origin + t for n, t in native_starts(log, mode).items()}
    command = ['perf', 'script', '-G', '-i', str(folder / 'perf.data'), '-F', 'pid,tid,time,period,ip,sym,dso']
    raw = subprocess.check_output(command, text=True, errors='replace')
    for count, (samples, events) in main_samples(raw.splitlines(), starts).items():
        total = events.total()
        print(f'{count} requested, {samples} main-thread samples, total period {total}')
        for symbol, weight in events.most_common(15):
            print(f'  {100 * weight / total:5.2f}% {symbol}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('mode', choices=['default', 'idle', 'stress', 'guards', 'exits'])
    parser.add_argument('--profile', action='store_true', help='include native perf.data main-thread self shares')
    args = parser.parse_args()
    windows = native_windows if (args.folder / 'FPSFrames.csv').exists() else classic_windows
    print('requested frames mean_ms p95_ms p99_ms worst_ms over_11.11ms_percent details')
    for count, stats, details in windows(args.folder, args.mode):
        print(count, stats[0], *(f'{x:.3f}' for x in stats[1:]), details)
    if args.profile:
        show_profile(args.folder, args.mode)
