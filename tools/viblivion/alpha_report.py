#!/usr/bin/env python3
"""Reject mixed builds, incomplete trials and empty alpha-test proofs."""
import argparse
import csv
from collections import Counter
import json
import re
import sys

from bench_frames import require
import bench_plan as plan
from geometry_report import gpu_export
from merge_xr import FORK, ROOT, UPSTREAM
from paired_checks import render_thread
from paired_plan import preset
from paired_report import report, export

DRAW = re.compile(r'AlphaProof tag=(\d+) func=(5|7) size=(\d+)x(\d+) touched=(\d+) colour=0 depth=0')


def differential(text, size):
    counts, visible, functions = Counter(), Counter(), Counter()
    for line in text.splitlines():
        if 'AlphaProof' not in line:
            continue
        match = DRAW.fullmatch(line)
        require(match, 'failed alpha replay: '+line)
        tag, func, width, height, touched = map(int, match.groups())
        require(tag <= 419 and (width, height) == tuple(size) and touched <= width*height*16,
                'unexpected proof target or readback')
        counts[tag-1] += 1
        functions[func] += 1
        visible[tag-1] += touched > 0
    require(visible[14] and visible[405], 'need visible grass and leaves')
    return dict(pairs=counts, painted=visible, functions=functions)


def proof(run, meta):
    require(meta['fork'] == FORK and meta['upstream'] == UPSTREAM and not meta['profile']
            and meta['scenario'] == 'paired' and meta['exit'] == 0, 'incorrect proof build or failed run')
    template = (ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes() == preset(template, True, meta['vr'], alpha='alpha-proof'),
            'proof quality drift')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text, 'RenderThread=1')
    log = (run/'bin/Harness.log').read_text(errors='replace')
    require(' quit\n' in log and 'RT watchdog:' not in text, 'incomplete alpha proof')
    return differential(text, plan.EYE if meta['vr'] else plan.DESKTOP)


def check(names, profile=False):
    require(len(set(names)) == len(names), 'duplicate runs')
    shared, results, diagnostics, intervals = {}, [], {}, []
    groups = {False: set(), True: set()}
    for name in names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run, 'invalid run')
        meta = json.loads((run/'meta.json').read_text())
        intervals.append((meta['started'], meta['finished']))
        require(meta['assets'] == plan.digest(ROOT/'assets.json'), 'different assets')
        variant = 'classic'
        if meta['engine'] == 'native':
            require(not (meta.get('release') or meta.get('geometry') or meta.get('validation'))
                    and meta['options'] == 'RenderThread=1', 'incorrect native run')
            variant = meta.get('alpha') or ('reference' if meta.get('reference') else 'off')
            require(meta['profile'] == profile and (not meta.get('reference') or variant == 'reference'),
                    'mixed trials')
            for key in ('kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'paired_plan', 'runner'):
                require(shared.setdefault(key, meta[key]) == meta[key], key+' drift')
            key = 'reference' if variant == 'reference' else 'port'
            digest = plan.digest(run/'bin/Oblivion')
            require(shared.setdefault(key, digest) == digest == meta['binary'], 'executable drift')
        groups[meta['vr']].add(variant)
        if variant == 'alpha-proof':
            diagnostics[name] = proof(run, meta)
        else:
            require(not (run/'stdout.log').exists() or 'AlphaProof' not in
                    (run/'stdout.log').read_text(errors='replace'), 'readback in timing run')
            results.append(report(run))
    required = {'off', 'alpha'}
    if not profile:
        required.update(('classic', 'reference', 'alpha-proof'))
    require(all(g == required for g in groups.values()), 'incomplete desktop or stereo matrix')
    require(shared.get('reference') != shared['port'], 'identical builds')
    intervals.sort()
    require(all(a < b for a, b in intervals) and all(a[1] < b[0] for a, b in zip(intervals, intervals[1:])),
            'overlapping launches')
    return results, diagnostics


def conditions(results, output):
    out = csv.writer(output, lineterminator='\n')
    out.writerow('run,mode,window,x,y,z,gpu_mhz,gpu_peak_mhz,temp_c,power_w,swap_mib,peak_swap_mib'.split(','))
    for trial in results:
        for name, row in trial['scenes'].items():
            host = row['host']
            freq, swap = host['freq1_input'], host['VmSwap']
            out.writerow([trial['name'], 'xr' if trial['vr'] else 'desktop', name, *trial['positions'][name],
                          round(freq['mean']/1e6, 1), round(freq['worst']/1e6, 1),
                          round(host['temp1_input']['mean']/1e3, 1),
                          round(host['power1_average']['mean']/1e6, 2),
                          round(swap['mean']/1024, 2), round(swap['worst']/1024, 2)])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--gpu-profile', action='store_true')
    modes.add_argument('--details', action='store_true')
    modes.add_argument('--conditions', action='store_true')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    results, proofs = check(args.names, args.gpu_profile)
    if args.conditions:
        conditions(results, sys.stdout)
    elif args.details:
        print(json.dumps(proofs, indent=2))
    else:
        (gpu_export if args.gpu_profile else export)(results, sys.stdout)
