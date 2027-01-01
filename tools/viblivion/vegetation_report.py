#!/usr/bin/env python3
"""Check shader replay, isolated GPU profiles and the paired timing controls."""
import argparse
import json
import re
import sys

from alpha_report import conditions, differential
from bench_frames import require
import bench_plan as plan
from geometry_report import gpu_export
from merge_xr import FORK, ROOT, UPSTREAM
from paired_checks import render_thread
from paired_plan import preset
from paired_report import report, export
from vegetation_checks import activation, fog_bindings, compiled_programs
from replay_checks import receipts


def proof(run, meta):
    require(meta['fork'] == FORK and meta['upstream'] == UPSTREAM and not meta['profile']
            and meta['scenario'] == 'paired' and meta['exit'] == 0, 'incorrect proof build or failed run')
    template = (ROOT/'input/Oblivion_default.ini').read_bytes()
    mode = meta.get('early') or meta.get('fog') or meta.get('quad')
    require(mode in ('early-proof', 'fog-proof', 'quad-proof'), 'wrong replay')
    ini = preset(template, True, meta['vr'], early=meta.get('early'), fog=meta.get('fog'), quad=meta.get('quad'))
    require((run/'start.ini').read_bytes() == ini,
            'proof quality drift')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text, 'RenderThread=1')
    activation(text, mode)
    log = (run/'bin/Harness.log').read_text(errors='replace')
    require(' quit\n' in log and 'RT watchdog:' not in text, 'incomplete vegetation proof')
    result = differential(text, plan.EYE if meta['vr'] else plan.DESKTOP)
    samples = re.findall(r'^EarlySample tag=(\d+) bytes=(\d+) blend=(\d+)$', text, re.M)
    tags = re.findall(r'^AlphaProof tag=(\d+) ', text, re.M)
    require(tags == [t for t, _, _ in samples], 'unmatched reference')
    repeated = receipts(text)
    if repeated:
        result['repeated'] = repeated
    if mode in ('fog-proof','quad-proof'):
        draws = tags+[t for t, _ in repeated]
        result['keys'] = fog_bindings(text, len(draws) if mode == 'fog-proof' else draws.count('15'))
        if mode == 'quad-proof':
            require(('406','1') in repeated and ('15','0') in repeated, 'missing repeated grass or leaves')
        touched = re.findall(r'^AlphaProof .* touched=(\d+) ', text, re.M)
        require(len(touched) == len(samples) and
                any(t == '406' and b == '1' and int(n) for (t, _, b), n in zip(samples, touched)),
                'no visible blended grass')
    result['compiled_bytes'] = compiled_programs(text)
    result['sampled_programs'] = samples
    result['skipped'] = text.count('EarlySkipped ')
    return result


def variant(meta, profile):
    require(meta.get('engine') == 'native' and not any(meta.get(k) for k in
            ('geometry', 'alpha', 'release', 'reference', 'validation'))
            and meta['options'] == 'RenderThread=1' and meta['profile'] == profile, 'mixed trials')
    require(sum(bool(meta.get(k)) for k in ('early','fog','quad')) <= 1, 'mixed shaders')
    if meta.get('previous'):
        require(not meta.get('early') and not meta.get('fog') and not meta.get('quad') and not profile, 'modified previous binary')
        return 'previous'
    return meta.get('early') or meta.get('fog') or meta.get('quad') or 'off'


def check(names, profile=False, family='early'):
    require(family in ('early','fog','quad'), 'invalid experiment')
    require(len(set(names)) == len(names), 'duplicate runs')
    shared, results, diagnostics, intervals = {}, [], {}, []
    groups = {False: set(), True: set()}
    for name in names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run, 'invalid run')
        meta = json.loads((run/'meta.json').read_text())
        intervals.append((meta['started'], meta['finished']))
        require(meta['assets'] == plan.digest(ROOT/'assets.json'), 'different assets')
        trial = 'classic'
        if meta['engine'] != 'classic':
            trial = variant(meta, profile)
            for key in ('kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'paired_plan', 'runner'):
                require(shared.setdefault(key, meta[key]) == meta[key], key+' drift')
            key = 'previous' if trial == 'previous' else 'port'
            digest = plan.digest(run/'bin/Oblivion')
            require(shared.setdefault(key, digest) == digest == meta['binary'], 'executable drift')
        groups[meta['vr']].add(trial)
        if trial == family+'-proof':
            diagnostics[name] = proof(run, meta)
        else:
            results.append(report(run))
    required = {'off', family}
    if not profile:
        required.update(('classic', 'previous', family+'-proof', family+'-grass', 'fog-leaves' if family == 'quad' else family+'-leaves'))
    require(all(g == required for g in groups.values()), 'incomplete desktop or stereo matrix')
    require(shared.get('previous') != shared['port'], 'identical builds')
    intervals.sort()
    require(all(a < b for a, b in intervals) and all(a[1] < b[0] for a, b in zip(intervals, intervals[1:])),
            'overlapping launches')
    return results, diagnostics


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--gpu-profile', action='store_true')
    modes.add_argument('--details', action='store_true')
    modes.add_argument('--conditions', action='store_true')
    trial = parser.add_mutually_exclusive_group()
    trial.add_argument('--fog', action='store_true')
    trial.add_argument('--quad', action='store_true')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    results, proofs = check(args.names, args.gpu_profile, 'quad' if args.quad else 'fog' if args.fog else 'early')
    if args.conditions:
        conditions(results, sys.stdout)
    elif args.details:
        print(json.dumps(proofs, indent=2))
    else:
        (gpu_export if args.gpu_profile else export)(results, sys.stdout)
