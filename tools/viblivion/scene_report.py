#!/usr/bin/env python3
"""Attribute complete in-scene GPU intervals to PC shader pass IDs."""

import argparse
from collections import Counter, defaultdict
import csv
import json
from math import isfinite
import struct
import sys

import bench_frames as metrics
from bench_frames import require
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report

ROW = struct.Struct('<QdII')
CAPACITY = 4 << 20


def intervals(stream, visit=None):
    header = stream.read(ROW.size)
    require(len(header) == ROW.size, 'missing scene trace header')
    count, zero, unused, overflow = ROW.unpack(header)
    require(not overflow, 'scene query overflow')
    require(0 < count < CAPACITY and zero == unused == 0, 'bad scene header')
    times = defaultdict(Counter)
    while count:
        n = min(count, 4096)
        chunk = stream.read(n * ROW.size)
        require(len(chunk) == n * ROW.size, 'short scene trace')
        for frame, ms, tag, reserved in ROW.iter_unpack(chunk):
            require(frame and isfinite(ms) and ms >= 0 and tag <= 419 and not reserved, 'bad interval')
            if visit is not None:
                visit(frame, tag-1, ms)
            times[frame][tag-1] += ms  # -1 is outside a tagged draw
        count -= n
    return times


def summarize(times, frames, gpu):
    require(frames and len(set(frames)) == len(frames), 'bad frame IDs')
    for frame in frames:
        require(frame in times and frame in gpu, 'unmatched scene frame')
        expected = float(gpu[frame]['gpu_scene'])
        require(expected > 0 and abs(times[frame].total()-expected) <= .00051, 'scene total mismatch')
    totals = [times[i].total() for i in frames]
    yield ('scene', len(frames), len(frames), sum(totals)/len(frames), max(totals), 100.)
    passes = {p for i in frames for p in times[i]}
    rows = []
    for p in sorted(passes):
        values = [times[i][p] for i in frames]
        active = sum(p in times[i] for i in frames)
        rows.append((p, len(frames), active, sum(values)/len(frames), max(values),
                     100*sum(values)/sum(totals)))
    yield from sorted(rows, key=lambda row: -row[3])


def scene_rows(run):
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine'] == 'native' and meta['profile'], 'native profile required')
    result = report(run)
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    _, presents, gpu = metrics.read_profiles(folder)
    with (folder/'scene.bin').open('rb') as stream:
        times = intervals(stream)
    for name, (a, b) in WINDOWS.items():
        ids = [row[1] for row in metrics.window(presents, start+a*NS, start+b*NS)[1:]]
        for tag, n, active, mean, worst, pct in summarize(times, ids, gpu):
            yield (run.name, 'xr' if result['vr'] else 'desktop', name, tag, n, active,
                   f'{mean:.5f}', f'{worst:.5f}', f'{pct:.3f}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    rows = [row for name in args.names for row in scene_rows(ROOT/'runs'/name)]
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow('run,mode,window,pass_id,frames,active,mean_ms,worst_ms,scene_pct'.split(','))
    out.writerows(rows)


if __name__ == '__main__':
    main()
