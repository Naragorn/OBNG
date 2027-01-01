#!/usr/bin/env python3
"""Separate the repeated vegetation intervals in the paired scene trace."""
import argparse
from collections import defaultdict
import csv
import json
from statistics import fmean
import sys

import bench_frames as metrics
from bench_frames import require
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report
from scene_report import intervals, summarize

# Only for these two scripted stops. DrawFrame iterates eyes in array order.
# In both stops, pass 400 splits the two independent grass intervals.
ORDER = (14, 405, 400, 405, 407)
LABELS = ('leaves', 'grass_first', 'pass_400', 'grass_second', 'grass_shadow')


def split(rows, xr):
    expected = ORDER * (2 if xr else 1)
    require(tuple(k for k, _ in rows) == expected, 'missing, repeated or reordered eye marker')
    output = {}
    for eye, name in enumerate(('left','right') if xr else ('desktop',)):
        base = eye * len(ORDER)
        for offset, label in enumerate(LABELS):
            output[name, label] = rows[base+offset][1]
        output[name,'grass'] = output[name,'grass_first'] + output[name,'grass_second']
    return output


def analyze(name):
    run = ROOT/'runs'/name
    require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine'] == 'native' and meta['profile'], 'native profile required')
    result = report(run, shader_pairs='shader_pairs' in meta)
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    _, presents, gpu = metrics.read_profiles(folder)
    ordered = defaultdict(list)

    def visit(frame, tag, duration):
        if tag in ORDER:
            ordered[frame].append((tag, duration))

    with (folder/'scene.bin').open('rb') as stream:
        times = intervals(stream, visit)
    for window, (a, b) in WINDOWS.items():
        ids = [row[1] for row in metrics.window(presents, start+a*NS, start+b*NS)[1:]]
        list(summarize(times, ids, gpu))
        samples = defaultdict(list)
        for i in ids:
            for key, ms in split(ordered[i], result['vr']).items():
                samples[key].append(ms)
        for (eye, label), values in samples.items():
            yield [name, window, eye, label, len(values), f'{fmean(values):.6f}', f'{max(values):.6f}']


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    require(len(set(args.names)) == len(args.names), 'duplicate runs')
    rows = [row for name in args.names for row in analyze(name)]
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow('run window view region presents mean_ms worst_ms'.split())
    out.writerows(rows)
