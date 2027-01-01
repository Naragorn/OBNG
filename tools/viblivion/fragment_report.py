#!/usr/bin/env python3
"""Pair live Vulkan fragment invocations with same-draw depth controls."""

import argparse
from collections import Counter
import csv
import json
import struct
import sys

import bench_frames as metrics
from bench_frames import require
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report
from vegetation_checks import selected, COMBINED

ROW = struct.Struct('<QQQIIII')
PASSES = (405, 14)


def records(stream):
    header = stream.read(ROW.size)
    require(len(header) == ROW.size, 'missing fragment header')
    remaining, *reserved = ROW.unpack(header)
    require(0 < remaining < 4 << 20 and not any(reserved), 'bad fragment count')
    while remaining:
        n = min(remaining, 4096)
        block = stream.read(n * ROW.size)
        require(len(block) == n * ROW.size, 'short fragment trace')
        yield from ROW.iter_unpack(block)
        remaining -= n


def collect(rows, selected, states=None):
    live, draws, prims, blended = Counter(), Counter(), Counter(), Counter()
    pairs = {}
    for frame, primitives, fragments, tag, state, sample, mode in rows:
        require(frame and tag in PASSES and mode <= 2 and (sample or not mode), 'bad counter key')
        if frame not in selected:
            continue
        key = (frame, tag)
        if not mode:
            if states is not None:
                states[frame, tag, state & 15] += 1
            draws[key] += 1
            prims[key] += primitives
            live[key] += fragments
            if state & 8:
                blended[key] += fragments
        if sample:
            require(state & 1 and not state & 128, 'missing depth or unexpected stencil')
            identity = frame, tag, state, primitives
            saved, counts = pairs.setdefault(sample, (identity, {}))
            require(saved == identity and mode not in counts, 'changed draw or repeated mode')
            counts[mode] = fragments
    for _, counts in pairs.values():
        require(len(counts) == 3, 'incomplete depth controls')
    return live, draws, prims, blended, pairs


def summarize(data, ids, tag):
    live, draws, prims, blended, pairs = data
    keys = [(frame, tag) for frame in ids]
    require(keys and all(draws[k] for k in keys), 'missing target draws')
    samples = [v for (fr, p, _, _), v in pairs.values() if p == tag and fr in ids]
    normal, always, never = [sum(v[i] for v in samples) for i in range(3)]
    require(always and sum(live[k] for k in keys), 'empty coverage')
    means = [round(sum(series[k] for k in keys)/len(keys), 2) for series in (draws, prims, live, blended)]
    return [tag, len(keys), *means, max(live[k] for k in keys), len(samples),
            sum(v[1] > 0 for v in samples), normal, always, never,
            round(100*(1-normal/always), 3)]


def check_comparison(launches):
    shared, intervals, modes, families = {}, [], set(), set()
    for meta in launches:
        require(meta.get('fragment_probe') is True and isinstance(meta['vr'], bool)
                and selected(meta) in (None,*COMBINED),
                'not a paired probe')
        for field in ('binary', 'kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'assets',
                      'plan', 'paired_plan', 'runner'):
            require(shared.setdefault(field, meta[field]) == meta[field], field+' drift')
        trial = selected(meta)
        if trial:
            families.add(trial)
        modes.add((meta['vr'], bool(trial)))
        intervals.append((meta['started'], meta['finished']))
    intervals.sort()
    require(len(intervals) == 4 and len(modes) == 4 and len(families) == 1,
            'need off and the same candidate in desktop and stereo')
    require(all(a < b for a, b in intervals) and all(a[1] < b[0] for a, b in zip(intervals, intervals[1:])),
            'overlapping launches')


def draw_states(states, frames, tag, draws):
    # Live draws only. Preserve zero-invocation calls in the denominator.
    counts = Counter()
    for (frame, shader, flags), count in states.items():
        if shader == tag and frame in frames:
            counts[flags] += count
    total = sum(draws[frame, tag] for frame in frames)
    require(total and sum(counts.values()) == total, 'depth-state totals do not match live draws')
    return [total]+[sum(n for state,n in counts.items() if state & mask == mask) for mask in (1,3,4,8,11)]


def diagnostic(run, show_states=False):
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('alpha', 'geometry', 'reference', 'release')), 'mixed run')
    result = report(run, fragments=True)
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    presents = metrics.trace(folder/'present.bin')
    ids = {w: {r[1] for r in metrics.window(presents, start+a*NS, start+b*NS)[1:]}
           for w, (a, b) in WINDOWS.items()}
    states = Counter() if show_states else None
    with (folder/'fragments.bin').open('rb') as f:
        data = collect(records(f), set.union(*ids.values()), states)
    for window, frames in ids.items():
        for tag in PASSES:
            counts = draw_states(states, frames, tag, data[1]) if show_states else []
            yield [run.name, 'xr' if result['vr'] else 'desktop', window, *summarize(data, frames, tag), *counts]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    parser.add_argument('--compare', action='store_true', help='require matched off and candidate runs in both modes')
    parser.add_argument('--states', action='store_true', help='also report depth and blend state counts')
    args = parser.parse_args()
    runs = [ROOT/'runs'/name for name in args.names]
    require(all(r.name == name and r.resolve() == r and r.parent == ROOT/'runs'
                for r, name in zip(runs, args.names)), 'invalid run')
    if args.compare:
        check_comparison(json.loads((r/'meta.json').read_text()) for r in runs)
    rows = [row for run in runs for row in diagnostic(run, args.states)]
    out = csv.writer(sys.stdout, lineterminator='\n')
    names = ('run,mode,window,pass,presents,draws_mean,primitives_mean,invocations_mean,'
             'blended_invocations_mean,invocations_worst,pairs,covered_pairs,live,always,never,avoided_pct')
    if args.states:
        names += ',draws,depth_test,depth_test_write,alpha_test,blend,blend_depth_test_write'
    out.writerow(names.split(','))
    out.writerows(rows)
