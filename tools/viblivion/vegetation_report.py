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
from vegetation_checks import activation, fog_bindings, compiled_programs, selected, dual_ini, wave_ini, mask_ini, wave_bindings
from replay_checks import receipts
from replay_report import mixed_proof


def proof(run, meta):
    require(meta['fork'] == FORK and meta['upstream'] == UPSTREAM and not meta['profile']
            and meta['scenario'] == 'paired' and meta['exit'] == 0, 'incorrect proof build or failed run')
    template = (ROOT/'input/Oblivion_default.ini').read_bytes()
    mode = selected(meta)
    require(mode in ('early-proof', 'fog-proof', 'quad-proof', 'dual-proof', 'wave-proof', 'mask-proof'), 'wrong replay')
    ini = preset(template, True, meta['vr'], early=meta.get('early'), fog=meta.get('fog'), quad=meta.get('quad'))
    if mode == 'wave-proof':
        ini = wave_ini(ini, meta)
    if mode == 'mask-proof':
        ini = mask_ini(ini, meta)
    if mode == 'dual-proof':
        ini = dual_ini(ini, meta)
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
    if mode == 'wave-proof':
        result['wave_pairs'] = wave_bindings(text, len(tags)+len(repeated))
    if mode in ('quad-proof','dual-proof','wave-proof','mask-proof'):
        mixed_proof(text, plan.EYE if meta['vr'] else plan.DESKTOP)
    if mode == 'fog-proof':
        result['keys'] = fog_bindings(text, len(tags)+len(repeated))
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
            ('geometry', 'alpha', 'release', 'reference', 'validation', 'tile','placement','grass_survey'))
            and meta['options'] == 'RenderThread=1' and meta['profile'] == profile, 'mixed trials')
    mode = selected(meta)
    if meta.get('presurvey'):
        require(not mode and not meta.get('previous'), 'changed pre-survey baseline')
        return 'previous'
    if meta.get('previous'):
        require(not mode and not profile, 'modified previous binary')
        return 'previous'
    return mode or 'off'


def check(names, profile=False, family='early'):
    require(family in ('early','fog','quad','dual','wave','mask'), 'invalid experiment')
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
            if family == 'wave' and trial == 'off' and meta['binary'] == plan.digest(ROOT/'Oblivion.dual'):
                trial = 'previous'
            for key in ('kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs', 'paired_plan', 'runner'):
                require(shared.setdefault(key, meta[key]) == meta[key], key+' drift')
            key = 'previous' if trial == 'previous' else 'port'
            digest = plan.digest(run/'bin/Oblivion')
            require(shared.setdefault(key, digest) == digest == meta['binary'], 'executable drift')
        groups[meta['vr']].add(trial)
        if trial == family+'-proof':
            diagnostics[name] = proof(run, meta)
        else:
            item = report(run)
            if family == 'wave' and trial == 'previous':
                require(item['options'] == 'RenderThread=1', 'expected original run with trial options off')
                item['options'] += '+previous'
            results.append(item)
    required = {'off', family}
    if not profile:
        required.update(('classic', 'previous', family+'-proof'))
        if family not in ('dual','wave','mask'):
            required.update((family+'-grass', 'early-leaves' if family == 'quad' else family+'-leaves'))
    if family in ('wave','mask') and profile:
        required = {'previous', family}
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
    for name in ('fog','quad','dual','wave','mask'):
        trial.add_argument('--'+name, dest='family', action='store_const', const=name, default='early')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    results, proofs = check(args.names, args.gpu_profile, args.family)
    if args.conditions:
        conditions(results, sys.stdout)
    elif args.details:
        print(json.dumps(proofs, indent=2))
    else:
        (gpu_export if args.gpu_profile else export)(results, sys.stdout)
