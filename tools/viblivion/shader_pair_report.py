#!/usr/bin/env python3
"""Compare vegetation pass times in four-Present blocks within the same process."""
import argparse
import csv
import json
from statistics import fmean, median
from struct import Struct
import sys

from bench_frames import read_profiles, require, window
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report
from scene_report import intervals, summarize
from vegetation_checks import selected

WORK = Struct('<QQIIII')
TAGS = (405, 14)
CAPACITY = 32768


def reference(frame, phase):
    return ((frame-1) % 4 in (0, 3)) == (phase == 1)


def decode(data, phase, fog, leaves_only=False, wave=False):
    require(phase in (1, 2) and 0 < len(data) <= CAPACITY*64 and not len(data) % 64,
            'invalid paired draw trace')
    output = {}
    for i, (signature, elements, draws, originals, specialized, reserved) in enumerate(WORK.iter_unpack(data)):
        frame, tag = i//2+1, TAGS[i%2]
        original = reference(frame, phase)
        require(not reserved and originals == (draws if original else 0), 'wrong or mixed module selection')
        if wave:
            require(specialized == (0 if original else draws), 'wrong wave state key')
        else:
            require(specialized <= draws and (not specialized or (fog and not original)), 'wrong state key')
        require(not leaves_only or tag == 14 or not specialized, 'unexpected grass fog key')
        require(elements >= draws and (draws or not (elements or signature)), 'inconsistent workload')
        output[frame, tag] = (signature, elements, draws, specialized)
    return output


def blocks(ids):
    require(ids and ids == list(range(ids[0], ids[-1]+1)), 'incomplete Presented range')
    starts = [i for i in ids if (i-1) % 4 == 0 and i+3 <= ids[-1]]
    require(starts, 'no complete block')
    return [range(i, i+4) for i in starts]


def details(groups, phase, samples):
    if not groups:
        return [0]+['']*7
    off, on, deltas = [], [], []
    for group in groups:
        for i in group:
            (off if reference(i, phase) else on).append(samples[i])
        deltas.append(fmean(on[-2:])-fmean(off[-2:]))
    values = (fmean(off), max(off), fmean(on), max(on), fmean(deltas), median(deltas))
    return [len(groups), *(f'{x:.6f}' for x in values), sum(d < 0 for d in deltas)]


def stable(group, work, gpu, tag):
    bad = ('pipelines_created','shaders_compiled','readbacks','ring_overflows')
    rows = [work[i, tag] for i in group]
    return (rows[0][2] and len({r[:3] for r in rows}) == 1 and
            not any(int(gpu[i][col]) for i in group for col in bad))


def summarize_window(ids, work, times, gpu, phase, fog, leaves_only=False, tags=TAGS, inactive=False):
    groups = blocks(ids)
    list(summarize(times, ids, gpu))  # Verify timestamps against the native scene totals.
    for tag in tags:
        matched = [g for g in groups if stable(g, work, gpu, tag)]
        sample = {i: times[i][tag] for i in ids}
        draws = sum(work[i, tag][2] for g in groups for i in g if not reference(i, phase))
        specialized = sum(work[i, tag][3] for g in groups for i in g)
        need_key = fog and (not leaves_only or tag == 14)
        require((draws or inactive) and (not need_key or specialized), 'no active shader in this window')
        for label, selected in [('all',groups),('matched',matched)]:
            yield [tag, draws, specialized, label, *details(selected, phase, sample)]


def whole_gpu(ids, work, gpu, phase, tags=TAGS):
    # A stable grass block can have different leaves and vice versa.
    groups = blocks(ids)
    matched = [g for g in groups if all(stable(g, work, gpu, tag) for tag in tags)]
    sample = {i: float(gpu[i]['gpu_ms']) for i in ids}
    require(all(0 < ms < float('inf') for ms in sample.values()), 'invalid GPU duration')
    draws = sum(work[i, tag][2] for g in groups for i in g if not reference(i, phase) for tag in tags)
    specialized = sum(work[i, tag][3] for g in groups for i in g for tag in tags)
    for label, selection in [('all',groups),('matched',matched)]:
        yield ['gpu_ms', draws, specialized, label, *details(selection, phase, sample)]


def analyze(run, meta, whole=False):
    result = report(run, shader_pairs=True)
    shadow=meta.get("gradient")
    family = shadow or selected(meta)
    tags=(405,) if shadow else TAGS
    phase = meta['shader_pairs']
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    work = decode((folder/'shader-pairs.bin').read_bytes(), phase, family == 'fog', wave=family == 'wave')
    if shadow:
        require(not any(row[2] for (_,tag),row in work.items() if tag==14),'unexpected leaf shader')
    _, presents, gpu = read_profiles(folder)
    with (folder/'scene.bin').open('rb') as stream:
        times = intervals(stream)
    for name, (a, b) in WINDOWS.items():
        ids = [row[1] for row in window(presents, start+a*NS, start+b*NS)[1:]]
        for row in summarize_window(ids, work, times, gpu, phase, family == 'fog',tags=tags,
                                    inactive=bool(shadow and name=='market')):
            yield [run.name, 'xr' if result['vr'] else 'desktop', family, phase, name, *row]
        if whole:
            for row in whole_gpu(ids, work, gpu, phase, tags):
                yield [run.name, 'xr' if result['vr'] else 'desktop', family, phase, name, *row]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--whole', action='store_true', help='also require matches on both vegetation passes for total GPU time')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    shared, rows, launches = {}, [], []
    for name in args.names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
        meta = json.loads((run/'meta.json').read_text())
        for field in ('binary', 'kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'assets',
                      'plan', 'paired_plan', 'runner'):
            require(shared.setdefault(field, meta[field]) == meta[field], field+' drift')
        require(shared.setdefault('gradient',meta.get('gradient'))==meta.get('gradient'),'mixed gradient modes')
        launches.append((meta['started'], meta['finished']))
        rows.extend(analyze(run, meta, args.whole))
    launches.sort()
    require(all(a < b for a,b in launches) and all(a[1] < b[0] for a,b in zip(launches, launches[1:])),
            'overlapping launches')
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(('run,mode,family,phase,window,pass,candidate_draws_all,specialized_draws_all,group,'
                  'blocks,reference_mean,reference_worst,candidate_mean,candidate_worst,'
                  'mean_delta_ms,median_delta_ms,faster_blocks').split(','))
    out.writerows(rows)


if __name__ == '__main__':
    main()
