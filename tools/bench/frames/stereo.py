#!/usr/bin/env python3
"""Measure OBVR stereo windows with CPU spans and optional paired D3D9 timestamps."""

import argparse
from collections import Counter, defaultdict
import csv
import json
import math
from pathlib import Path
import re
import statistics

PASS = 'scene_pass'
COPY = 'eye_capture'


def headset(summary, log):
    if not summary.startswith('# ') or not summary.splitlines()[0].endswith(' - PASS'):
        raise ValueError('expected a passing harness run')
    if 'Problems:' in summary or not re.search(r'^- exclusive\b', summary, re.M):
        raise ValueError('expected an exclusive run without problems')
    if 'HandScript: finished' not in log or 'HandScript: WARNING' in log:
        raise ValueError('incomplete script or warning')
    match = re.search(r'^- stand-in headset: (.+?) - (\d+x\d+) an eye, ([\d.]+) Hz, IPD ([\d.]+) mm',
                      summary, re.M)
    if not match or not 0 < float(match[3]) < 1000:
        raise ValueError('expected a stand-in headset with a valid rate')
    return match[0][2:], float(match[3])


def bounds(meta, log, window, skip, duration):
    rate = meta['qpc_frequency']
    if rate <= 0 or skip < 0 or not math.isfinite(skip):
        raise ValueError('invalid QPC rate or guard')
    marks = re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)
    stamps = {m: int(t) for m, t in marks}
    if len(stamps) != len(marks):
        raise ValueError('duplicate marks')
    a, b = window.split(':')
    lo, hi = stamps[a]+round(rate*skip), stamps[b]
    if duration is not None:
        if not math.isfinite(duration) or duration <= 0 or lo+round(rate*duration) > hi:
            raise ValueError('invalid duration or exceeds window')
        hi = lo+round(rate*duration)
    if any(stamps[a] < tick < hi for tick in stamps.values()):
        raise ValueError('intervening mark')
    if not meta['start_tick'] <= lo < hi <= meta['end_tick']:
        raise ValueError('capture fails to cover requested window')
    return lo, hi


def read_capture(run, *, cpu_only=False):
    captures = list(run.glob('OBVR-performance-*/manifest.json'))
    if len(captures) != 1:
        raise ValueError('expected exactly one profiler capture')
    path = captures[0]
    meta = json.loads(path.read_text())
    timed = not cpu_only
    if meta['gpu_timing'] is not timed:
        raise ValueError('capture GPU timing mode disagrees with command')
    if (meta['status'] != 'complete' or meta['truncated_capacity']
            or meta['mode'] != 'window' or meta['schema_version'] != 1):
        raise ValueError('expected a complete profiler window')

    def read(name, key, *, empty=False):
        with (path.parent/name).open(newline='') as handle:
            rows = list(csv.DictReader(handle))
        if (not rows) != empty or len(rows) != meta[key]:
            raise ValueError(f'unexpected row count in {name}')
        return rows
    gpu = read('gpu_samples.csv', 'gpu_count', empty=cpu_only)
    return meta, read('cpu_events.csv', 'event_count'), read('frames.csv', 'frame_count'), gpu or None


def identity(row):
    # OBVR's GPU eye copy sets eye and current VR frame but no pass index.
    # Its CPU counterpart sets eye and pass index but no VR frame.
    kind = row['event_type']
    return int(row['present_id']), kind, int(row['eye'] if kind == COPY else row['pass_index'])


def ticks(row):
    start, end = int(row['start_tick']), int(row['end_tick'])
    if start <= 0 or end < start:
        raise ValueError('bad timestamp')
    return start, end


def cost(row, rate):
    start, end = ticks(row)
    if rate <= 0:
        raise ValueError('bad frequency')
    return (end-start)*1000/rate


def unique(collection, key):
    rows = collection.get(key, [])
    if len(rows) != 1:
        raise ValueError(f'expected one {key}, found {len(rows)}')
    return rows[0]


def check_vr(row, frame):
    if row['vr_frame_id'] not in ('0', frame['vr_frame_id']):
        raise ValueError('inconsistent VR frame')


def stats(series, hz):
    values = sorted(series)
    n = len(values)
    return (f'{n} samples, ms mean {statistics.mean(values):.3f} p95 {values[math.ceil(.95*n)-1]:.3f} '
            f'p99 {values[math.ceil(.99*n)-1]:.3f} worst {values[-1]:.3f} '
            f'over {sum(v*hz > 1000 for v in values)}')

def pass_times(span, device, frame, rate, lo, hi):
    pattern = tuple(identity(r)[1:] for r in span)
    if pattern not in (((PASS, 0), (COPY, 0), (PASS, 1), (COPY, 1)),
                       ((PASS, 0), (COPY, 0), (COPY, 1))):
        raise ValueError(f'unexpected or incomplete stereo sequence {pattern}')
    pid = int(frame['present_id'])-1
    if len(span) == 3 and device is not None and device.get((pid, PASS, 1)):
        raise ValueError('unpaired second GPU pass')
    metrics = Counter()
    end, gpu_end, freq = lo, 0, 0
    for event in span:
        start, stop = ticks(event)
        if start < end or stop > hi or event['status'] != '0':
            raise ValueError('bad or overlapping CPU event')
        end = stop
        check_vr(event, frame)
        key = identity(event)
        metrics[key[1] + '.cpu'] += cost(event, rate)
        if device is None:
            continue
        sample = unique(device, key)
        check_vr(sample, frame)
        if sample['status'] != 'ready':
            raise ValueError(f'GPU query {key} {sample["status"]}')
        new_freq = int(sample['frequency'])
        gpu_start, stop = ticks(sample)
        if (freq and freq != new_freq) or gpu_start < gpu_end:
            raise ValueError('incompatible or overlapping GPU queries')
        gpu_end, freq = stop, new_freq
        ms = cost(sample, freq)
        metrics[key[1] + '.gpu'] += ms
        metrics[f'{key[1]}.{key[2]}.gpu'] = ms
    return len(span)-2, metrics


def index(cpu, frames, gpu):
    waits, presents, events = defaultdict(list), defaultdict(list), defaultdict(list)
    device, by_frame = defaultdict(list), defaultdict(list)
    for row in cpu:
        pid = int(row['present_id'])
        kind = row['event_type']
        if kind == 'poses_wait':
            waits[pid].append(row)
        elif kind == 'present':
            presents[pid].append(row)
        elif kind in (PASS, COPY):
            events[pid].append(row)
    for row in gpu:
        if row['event_type'] in (PASS, COPY):
            device[identity(row)].append(row)
    for row in frames:
        by_frame[int(row['present_id'])].append(row)
    return waits, presents, events, device, by_frame

def analyze(cpu, frames, gpu, rate, lo, hi):
    waits, presents, events, device, by_frame = index(cpu, frames, gpu or ())
    if gpu is None:  # Explicitly untimed. An empty timed capture must still fail.
        device = None
    ordered = sorted((ticks(r)[1], key) for key, group in waits.items() for r in group)
    if not ordered or ordered[0][0] > lo or ordered[-1][0] < hi:
        raise ValueError('pose waits do not bracket the window')
    totals = defaultdict(list)
    passes = set()
    for (start, pid), (end, next_id) in zip(ordered, ordered[1:]):
        if start < lo or end > hi:
            continue
        if next_id != pid+1 or end <= start:
            raise ValueError('nonconsecutive stereo frames')
        first, last = unique(waits, pid), unique(waits, next_id)
        # Profiler::OnPresentBegin advances the counter after scene and
        # eye queries. The present and frame refer to the incremented ID.
        present = unique(presents, next_id)
        frame = unique(by_frame, next_id)
        if frame['delivered_mode'] != 'world_dual':
            raise ValueError('expected both eyes every frame')
        for row in (first, last, present, frame):
            if row['status'] != '0':
                raise ValueError('failed wait, present or submission')
        check_vr(first, frame)
        draw_end, done = ticks(present)
        until = ticks(last)[0]
        if not start <= draw_end <= done <= until:
            raise ValueError('unexpected present ordering')
        n, costs = pass_times(sorted(events[pid], key=ticks), device, frame, rate, start, draw_end)
        passes.add(n)
        if len(passes) > 1:
            raise ValueError('mixed one- and two-pass stereo')
        costs['work'] = (until-start)*1000/rate
        costs['interval'] = (end-start)*1000/rate
        costs['through_present'] = (done-start)*1000/rate
        costs['after_present'] = (until-done)*1000/rate
        for key, value in costs.items():
            totals[key].append(value)
    if not totals:
        raise ValueError('no complete stereo frames')
    return passes.pop(), totals


def measure_windows(capture, log, windows, skip, duration):
    meta, cpu, frames, gpu = capture
    rate = meta['qpc_frequency']
    passes, previous_end, ticks_kept = None, 0, 0
    totals = defaultdict(list)
    for window in windows:
        lo, hi = bounds(meta, log, window, skip, duration)
        if lo < previous_end:
            raise ValueError('overlapping or reversed windows')
        count, data = analyze(cpu, frames, gpu, rate, lo, hi)
        if passes is not None and passes != count:
            raise ValueError('different passes across windows')
        passes = count
        for key, values in data.items():
            totals[key].extend(values)
        previous_end = hi
        ticks_kept += hi-lo
    if not totals:
        raise ValueError('no windows')
    return passes, totals, ticks_kept/rate


def report(run, windows, skip, duration, cpu_only):
    log = (run/'OBVR.log').read_text(errors='replace')
    label, hz = headset((run/'summary.md').read_text(errors='replace'), log)
    capture = read_capture(run, cpu_only=cpu_only)
    passes, totals, seconds = measure_windows(capture, log, windows, skip, duration)
    print(run.name, label)
    print(f'{", ".join(windows)} +{skip:g}s for {seconds:g}s, {passes} scene pass(es), two copies')
    if cpu_only:
        print('CPU spans only, GPU timing was disabled')
    else:
        print('GPU status across entire capture', dict(Counter(r['status'] for r in capture[3])))
    for key in sorted(totals):
        print(f'{key:<21}', stats(totals[key], hz))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('window', help='START:STOP mark names')
    parser.add_argument('--skip-after', type=float, default=3)
    parser.add_argument('--duration', type=float, help='seconds after guard, default until stop mark')
    parser.add_argument('--also', action='append', default=[], help='additional START:STOP after this window')
    parser.add_argument('--cpu-only', action='store_true', help='require a capture with GPU timing disabled')
    args = parser.parse_args()
    try:
        report(args.run, [args.window, *args.also], args.skip_after, args.duration, args.cpu_only)
    except (ValueError, KeyError, OSError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
