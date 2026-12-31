#!/usr/bin/env python3
"""Check both engine controls, active routes, and the same-build GPU proof."""

import argparse
import csv
import json
import sys

from bench_frames import require
import bench_plan as plan
from geometry_checks import differential, PAIR
from merge_xr import FORK, ROOT, UPSTREAM
from paired_checks import render_thread
from paired_plan import preset
from paired_report import export, report


def proof(run, meta):
    require(meta['fork'] == FORK and meta['upstream'] == UPSTREAM and not meta['profile']
            and meta['scenario'] == 'paired' and meta['exit'] == 0, 'incorrect proof build or failed run')
    template = (ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes() == preset(template, True, meta['vr'], geometry='proof'),
            'proof quality drift')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text, 'RenderThread=1')
    data = differential(text)
    size = plan.EYE if meta['vr'] else plan.DESKTOP
    require(all((int(row[1]), int(row[2])) == tuple(size) for row in PAIR.findall(text)),
            'different target size')
    return data


def check(names, *, battery=False, profile=False):
    require(len(set(names)) == len(names), 'duplicate runs')
    required = {'reference', 'grass', 'land', 'both'}
    if not profile:
        required.update(('classic', 'proof'))
    groups = {False: set(), True: set()}
    binaries, shared, results, diagnostics, intervals = {}, {}, [], {}, []
    for name in names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run, 'invalid run')
        meta = json.loads((run/'meta.json').read_text())
        vr = meta['vr']
        intervals.append((meta['started'], meta['finished']))
        require(meta['assets'] == plan.digest(ROOT/'assets.json'), 'different assets')
        variant = 'classic'
        if meta['engine'] == 'native':
            variant = 'reference' if meta.get('reference') else meta.get('geometry')
            require(variant in required - {'classic'} and meta['options'] == 'RenderThread=1'
                    and meta['profile'] == profile and not meta.get('release'), 'incorrect native run')
            for key in ('kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'paired_plan'):
                require(shared.setdefault(key, meta[key]) == meta[key], key+' drift')
            build = 'reference' if variant == 'reference' else 'port'
            digest = plan.digest(run/'bin/Oblivion')
            require(binaries.setdefault(build, digest) == digest == meta['binary'], 'executable drift')
        require(variant in required, 'unexpected variant')
        groups[vr].add(variant)
        if variant == 'proof':
            diagnostics[name] = proof(run, meta)
        else:
            results.append(report(run, battery=battery))
    require(all(group == required for group in groups.values()), 'incomplete desktop or stereo matrix')
    require(binaries['reference'] != binaries['port'], 'identical executables')
    intervals.sort()
    require(all(a < b for a, b in intervals) and all(a[1] < b[0] for a, b in zip(intervals, intervals[1:])),
            'overlapping launches')
    return results, diagnostics, binaries


def gpu_export(results, output):
    # The profiler assigns work to the Present that ends the interval.
    # A Present count may differ from the complete game or eye interval count.
    writer = csv.writer(output, lineterminator='\n')
    fields = ('gpu_ms', 'gpu_scene', 'gpu_water', 'gpu_offscreen', 'gpu_post', 'gpu_other',
              'draws', 'fence_ms', 'ring_kb', 'ring_overflows')
    columns = [(key, metric) for key in fields for metric in ('mean', 'worst')]
    writer.writerow(['run', 'mode', 'options', 'scene', 'presents', 'gpu_mhz'] +
                    [key+'_'+metric for key, metric in columns])
    for trial in results:
        require(trial['profile'], 'missing timestamp profile')
        for scene, data in trial['scenes'].items():
            vk = data['vk']
            clock = data['host']['freq1_input']['mean'] / 1e6
            writer.writerow([trial['name'], 'xr' if trial['vr'] else 'desktop', trial['options'], scene,
                             vk['gpu_ms']['n'], round(clock, 1)] +
                            [f'{vk[k][m]:.3f}' for k, m in columns])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--battery', action='store_true', help='require battery power throughout the timing matrix')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--gpu-profile', action='store_true', help='require a separate native timestamp matrix')
    modes.add_argument('--details', action='store_true', help='write proof and submission counts instead of timing CSV')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    rows, proofs, hashes = check(args.names, battery=args.battery, profile=args.gpu_profile)
    if args.gpu_profile:
        gpu_export(rows, sys.stdout)
    elif args.details:
        submissions = {row['name']: row['geometry'] for row in rows if row.get('geometry')}
        positions = {row['name']: row['positions'] for row in rows}
        clocks = {row['name']: {scene: round(data['host']['freq1_input']['mean']/1e6, 1)
                                for scene, data in row['scenes'].items()} for row in rows}
        print(json.dumps(dict(positions=positions, gpu_mhz=clocks, power='battery' if args.battery else 'AC', power_limit_uw=plan.POWER,
                              binaries=hashes, proofs=proofs, submissions=submissions), indent=2))
    else:
        export(rows, sys.stdout)
