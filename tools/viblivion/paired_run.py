#!/usr/bin/env python3
"""Run pairs one at a time. Neither engine is deployed to the player."""

import argparse
import json
import re
import shutil
import subprocess
import sys
import time

import bench_native as native
import tile_checks as tiles
import opaque_checks as opaque
import post_checks as post
import gradient_checks as gradients
import clear_checks as clears
import mirror_checks as mirrors
from bench_frames import require
import bench_plan as plan
from merge_xr import FORK, ROOT, UPSTREAM
from paired_plan import ALPHA, EARLY, FOG, QUAD, GEOMETRY, hand_script, preset
from paired_validation import validation as validate
from vegetation_checks import probe_ini, pair_ini, coverage_ini, dual_ini, wave_ini, mask_ini, COMBINED, DUAL, WAVE, MASK

BASE = plan.PROJECT/'build-engine'
OBNG = BASE/'cross30/base'
OBVR = BASE/'land30/controls'
FRAMES = plan.PROJECT/'tools/bench/frames'
PLUGINS = [OBNG/'OBNG.dll', OBNG/'OBNG.ini', OBVR/'OBVR.dll', OBVR/'OBVR.ini', BASE/'assets29/OBNG-texconv.exe']
OBSERVER = plan.PROJECT/'build-frames/OBNGFrames.dll'


SURVEY_OBSERVER = ROOT/'grass-frames/OBNGFrames.dll'
MULTIVIEW = ('mv','mv-proof','mv-core','mv-sync','pre-mv','pre-mv-core')


def classic_observers(vr, survey, fixed=False, version=2):
    if survey and version==2:
        return [ROOT/('grass-fixed-v2' if fixed else 'grass-frames-v2')/'OBNGFrames.dll']
    require(not survey or version==1, 'unknown observer')
    if fixed:
        require(survey, 'fixed draws require private observer')
        return [ROOT/'grass-fixed/OBNGFrames.dll']
    if survey:
        return [SURVEY_OBSERVER]
    return [] if vr else [OBSERVER]


def classic_args(run, vr, survey=False, fixed=False, version=2, passes=False):
    args = [sys.executable, '-B', FRAMES/'host.py', sys.executable, '-B', plan.HERE/'paired_classic.py',
            run/'scenario.txt', '--headless', '--parallel', '--no-steamvr', '--exclusive', '--artifact-root', run,
            '--headset', 'dreamair', '--eye', '4036x3376', '--hz', '90', '--ipd', '63',
            '--save', plan.SAVE, '--start-timeout', '100', '--run-timeout', '260']
    for src in PLUGINS:
        args += ['--plugin', src]
    for observer in classic_observers(vr, survey, fixed, version):
        args += ['--env', 'OBNG_FRAME_TRACE=1', '--plugin', observer]
    if fixed:
        args += ['--game-file', run/'OBNGFixed.bin']
    if survey:
        args += ['--env', 'OBNG_GRASS_SURVEY='+('2' if vr else '1')]
    if passes:
        require(not survey and not fixed, 'separate GPU timings from grass diagnostics')
        for change in ('Probe:GpuPasses=1','Probe:GpuPassesEvery=5','Log:SummaryEverySeconds=3'):
            args += ['--plugin-set','OBNG.ini:'+change]
    return list(map(str, args))


def classic(run, vr, survey=False, fixed=None, passes=False, *, single=False):
    require(not single or (vr and not (survey or fixed or passes)), 'single pass requires a plain XR timing')
    run.mkdir(parents=True)
    (run/'scenario.txt').write_text(hand_script(vr, single))
    if fixed:
        (run/'OBNGFixed.bin').write_bytes(fixed)
    args = classic_args(run, vr, survey, bool(fixed), passes=passes)
    meta = dict(vr=vr, engine='classic', command=args, wrapper=plan.digest(plan.HERE/'paired_classic.py'), assets=plan.digest(native.ROOT/'assets.json'),
                files={p.name: plan.digest(p) for p in PLUGINS+classic_observers(vr, survey, bool(fixed))},
                pass_profile=passes, grass_survey=survey, grass_format=2 if survey else None, grass_fixed=plan.digest(run/'OBNGFixed.bin') if fixed else None,
                started=time.monotonic_ns())
    if single:
        meta['single'] = True
    with (run/'console.log').open('xb') as log:
        proc = subprocess.run(args, cwd=plan.PROJECT, stdout=log, stderr=subprocess.STDOUT)
    meta.update(exit=proc.returncode, finished=time.monotonic_ns())
    (run/'meta.json').write_text(json.dumps(meta, indent=2)+'\n')
    slots = list(run.glob('scenario/*-slot*'))
    require(len(slots) == 1, f'slot launch failed: {run}/console.log')
    log = (slots[0]/'OBVR.log').read_text(errors='replace')
    require('HandScript: finished' in log and 'HandScript: WARNING' not in log, 'incomplete classic script')
    if vr:
        require(proc.returncode == 0, 'OBVR failed, inspect summary')
    else:
        import frames
        frames.read_run(slots[0], True, '1280x800')


def gamescope(vr):
    w, h = map(str, plan.EYE if vr else plan.DESKTOP)
    cursor = plan.PROJECT.parent/'OBVR/tools/harness-cursor.png'
    return ['--backend', 'headless', '-W', w, '-H', h, '-w', w, '-h', h, '-r', '1000',
            '--cursor', str(cursor), '--']


def align(args, vr):
    args[1:args.index('--')+1] = gamescope(vr)
    return args


def write_ini(run, meta, ini):
    (run/'start.ini').write_bytes(ini)
    (run/'user/My Games/Oblivion/Oblivion.ini').write_bytes(ini)
    meta['ini'] = plan.digest(run/'start.ini')


def configure(run, meta, options, release=False, geometry=None, alpha=None, early=None, fog=None, quad=None):
    align(meta['command'], meta['vr'])
    ini = preset((run/'bin/Oblivion_default.ini').read_bytes(), True, meta['vr'], meta['profile'], release, geometry, alpha, early, fog, quad)
    if quad:
        meta['quad'] = quad
    if fog:
        meta['fog'] = fog
    if early:
        meta['early'] = early
    if alpha:
        meta['alpha'] = alpha
    write_ini(run, meta, ini)
    meta.update(engine='native', scenario='paired', upstream=UPSTREAM, fork=FORK, options=options, release=release, geometry=geometry,
                paired_plan=plan.digest(plan.HERE/'paired_plan.py'))
    meta['command'][-1:-1] = ['--setenv', 'VIBLIVION_OPT', options]


def check_candidate(variant):
    require(variant not in ('fog','fog-grass','fog-leaves'), 'fog specialization failed the image check')


def diagnostic_mode(variant, gpu_profile=False, fragment_probe=False, shader_pairs=None, shader_validation=None):
    check_candidate(variant)
    if variant=='post-trace':
        require(not (gpu_profile or fragment_probe or shader_pairs is not None or shader_validation),
                'post trace must run alone')
    if variant in ('mask-proof',*gradients.PROOFS,clears.PROOF,mirrors.PROOF):
        require(not (gpu_profile or fragment_probe or shader_pairs is not None or shader_validation),
                'vegetation proof must run alone')
    if variant in ('grass-survey','placement-control'):
        require(not (gpu_profile or fragment_probe or shader_pairs is not None or shader_validation),
                'grass survey requires a standalone diagnostic')
        return None
    if variant in opaque.COUNTERS:
        require(shader_pairs in (1,2), 'order counters require paired draws')
    if variant in (*tiles.TRIALS,*opaque.TRIALS,*gradients.LIVE,clears.TRIAL):
        require(not fragment_probe and (variant in (*tiles.LIVE,*opaque.LIVE,*gradients.LIVE,clears.TRIAL) or not any((gpu_profile, shader_validation, shader_pairs))),
                "geometry proof cannot be profiled")
        if shader_validation is not None:
            require(shader_validation in ('core','sync') and not gpu_profile, 'standalone geometry validation required')
        if shader_pairs is not None:
            require(not (gpu_profile or shader_validation) and shader_pairs in (1,2), "standalone geometry pairs required")
        return shader_validation
    if shader_validation is not None:
        require(shader_validation in ('core','sync') and variant in COMBINED and
                not (gpu_profile or fragment_probe or shader_pairs is not None), 'standalone shader validation required')
        return shader_validation
    if shader_pairs is not None:
        require(not (gpu_profile or fragment_probe) and variant in COMBINED, 'standalone shader pairs required')
    if fragment_probe:
        require(not gpu_profile and variant in (None,*COMBINED), 'probe requires a native off or shader path')
    return variant if variant in ('core', 'sync') else None


def prepare_renderer(root, run, meta, variant, options, multiview):
    baselines = {'previous':'Oblivion.alpha', 'reference':'Oblivion.preport', 'presurvey':'Oblivion.pre-survey'}
    baselines['pre-mv'] = 'Oblivion.clear'
    baselines['before-pixels'] = 'Oblivion.before-pixels'
    baselines['pre-mv-core'] = baselines['pre-mv']
    if variant in baselines:
        reference = root/baselines[variant]
        require(reference.is_file() and not reference.is_symlink(), 'missing reference binary')
        shutil.copy2(reference, run/'bin/Oblivion')
        meta.update(binary=plan.digest(run/'bin/Oblivion'))
        meta[variant] = True
    stamp = root/'mv_base/depth-count.sha256'
    counter = stamp.is_file() and stamp.read_text().strip()==meta['binary']
    require(counter==(variant=='depth-near-count'),'wrong renderer for the depth counter selection')
    configure(run, meta, options, variant == 'release', variant if variant in GEOMETRY else None,
              variant if variant in ALPHA else None, variant if variant in EARLY else None,
              variant if variant in FOG else None, variant if variant in QUAD else None)
    if multiview and variant not in baselines:
        meta['multiview'] = variant
        edits = {'VR':dict(bVulkanMultiview=1,bMultiviewTrace=1,bMultiviewProof=int(variant=='mv-proof'))}
        write_ini(run,meta,plan.apply_settings((run/'start.ini').read_bytes(),edits))
    if variant=='post-trace':
        meta['post_trace']=True
        write_ini(run,meta,post.settings((run/'start.ini').read_bytes(),meta))
    if variant=='eye-work':
        meta['eye_work']=True
        write_ini(run,meta,plan.apply_settings((run/'start.ini').read_bytes(),{'VR':{'bBenchEyeCost':1}}))


def native_run(name, vr, variant, gpu_profile=False, fragment_probe=False, shader_pairs=None, shader_validation=None, *, fixed=None):
    if variant in ('eye-work','before-pixels'):
        require(vr and not any((gpu_profile,fragment_probe,shader_pairs,shader_validation,fixed)),
                'standalone XR control required')
    multiview = variant in MULTIVIEW
    require(not multiview or (vr and not any((gpu_profile,fragment_probe,shader_pairs,shader_validation,fixed))),
            'multiview requires a standalone XR run')
    require(variant!=mirrors.PROOF or vr,'mirror requires XR')
    require(not fixed or variant in ('grass-survey','placement-control'), 'unsupported replay variant')
    require(variant != 'placement-control' or fixed, 'placement control requires a frozen packet')
    validation = diagnostic_mode(variant, gpu_profile, fragment_probe, shader_pairs, shader_validation)
    profile = shader_pairs is not None or fragment_probe or gpu_profile or bool(validation) or variant in ('profile','coverage','post-trace')
    profile = profile or variant == 'eye-work'
    if variant in ('mv-core','mv-sync','pre-mv-core'):
        validation = variant.rsplit('-',1)[1]
    options = 'RenderThread='+('0' if variant == 'serial' else '1')

    def prepare(root, run, meta):
        prepare_renderer(root,run,meta,variant,options,multiview)
        if variant in ('placement','placement-control'):
            meta['placement'] = True
            write_ini(run,meta,plan.apply_settings((run/'start.ini').read_bytes(),{'Display':{'bBenchGrassPlacement':1}}))
        if variant in ('grass-survey','placement-control'):
            meta['grass_survey'] = True
            meta['grass_format'] = 2
            if fixed:
                path = run/'bin/OBNGFixed.bin'
                path.write_bytes(fixed)
                meta['grass_fixed'] = plan.digest(path)
                meta['command'][-1:-1] = ['--setenv', 'OBNG_GRASS_FIXED', '1']
            meta['command'][-1:-1] = ['--setenv', 'OBNG_GRASS_SURVEY', '2' if vr else '1']
        if variant in tiles.TRIALS:
            meta['tile'] = variant
            if shader_pairs is not None:
                meta['shader_pairs'] = shader_pairs
            write_ini(run, meta, tiles.tile_ini((run/'start.ini').read_bytes(), meta))
        if variant in opaque.TRIALS:
            meta['opaque'] = variant
            if shader_pairs is not None:
                meta['shader_pairs'] = shader_pairs
            write_ini(run,meta,opaque.settings((run/'start.ini').read_bytes(),meta))
        if variant==mirrors.PROOF:
            meta['mirror']=variant
            write_ini(run,meta,mirrors.settings((run/'start.ini').read_bytes(),meta))
        if variant in clears.CHOICES:
            meta['clear']=variant
            if shader_pairs is not None:
                meta['shader_pairs']=shader_pairs
            write_ini(run,meta,clears.settings((run/'start.ini').read_bytes(),meta))
        if variant in (*gradients.PROOFS,*gradients.LIVE):
            meta['gradient'] = variant
            if shader_pairs is not None:
                meta['shader_pairs']=shader_pairs
            write_ini(run,meta,gradients.settings((run/'start.ini').read_bytes(),meta))
        if variant in MASK:
            meta['mask'] = variant
            write_ini(run, meta, mask_ini((run/'start.ini').read_bytes(), meta))
        if variant in WAVE:
            meta['wave'] = variant
            write_ini(run, meta, wave_ini((run/'start.ini').read_bytes(), meta))
        if variant in DUAL:
            meta['dual'] = variant
            write_ini(run, meta, dual_ini((run/'start.ini').read_bytes(), meta))
        if variant == 'coverage':
            meta['coverage'] = True
            write_ini(run, meta, coverage_ini((run/'start.ini').read_bytes(), meta))
        if shader_pairs is not None and variant not in (*tiles.TRIALS,*opaque.TRIALS,*gradients.LIVE,clears.TRIAL):
            meta['shader_pairs'] = shader_pairs
            write_ini(run, meta, pair_ini((run/'start.ini').read_bytes(), meta))
        if fragment_probe:
            write_ini(run, meta, probe_ini((run/'start.ini').read_bytes(), meta))
            meta['fragment_probe'] = True
        if validation:
            meta['validation'] = validation
            ini = plan.apply_settings((run/'start.ini').read_bytes(),
                                      {'General': {'sHarnessShots': '18,52', 'iHarnessShotMethod': 1}})
            write_ini(run, meta, ini)
            meta['command'][-1:-1] = ['--ro-bind', str(root/'layers'), '/home/layers',
                                      '--setenv', 'VK_LAYER_PATH', '/home/layers/usr/share/vulkan/explicit_layer.d',
                                      '--setenv', 'VK_RHI_VALIDATION', validation]

    with (native.host.SLOTS/'exclusive-gate.lock').open('rb') as gate, (native.host.SLOTS/'runs.lock').open('rb') as lock:
        native.lock(gate)
        native.lock(lock)
        native.measure(ROOT, name, vr, profile, prepare)
        if validation:
            text = (ROOT/'runs'/name/'bin/RHI.log').read_text(errors='replace')
            require(f'validation layer enabled ({validation})' in text, 'missing validation layer')
            warnings = validate((ROOT/'runs'/name/'bin/VkValidation.log').read_text(errors='replace'))
            if variant in ('mv-core','mv-sync'):
                from multiview_report import diagnostic
                diagnostic(ROOT/'runs'/name)
            print('Validation warnings', warnings, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exclusive', required=True, action='store_true')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--gpu-profile', action='store_true', help='collect native Vulkan timestamps')
    mode.add_argument('--shader-validation', choices=('core','sync'), help='validate a native early, quad, dual, wave, mask, opaque, order or tile run')
    mode.add_argument('--shader-pairs', type=int, choices=(1,2),
                      help='diagnostic four-frame blocks with native early, quad, dual, wave, mask, opaque, order or tile, 1 for ABBA or 2 for BAAB')
    mode.add_argument('--fragment-probe', action='store_true',
                      help='collect invocation and depth controls on native off, early, quad, dual or wave, no timing')
    choices = '|'.join(('profile','grass-survey','placement','post-trace','coverage','serial','core','sync','release','reference','previous','presurvey', *GEOMETRY, *ALPHA, *EARLY, 'fog-proof', *QUAD, *DUAL, *WAVE, *MASK, *gradients.PROOFS, *gradients.LIVE, *clears.CHOICES, mirrors.PROOF, *opaque.TRIALS, *tiles.TRIALS))
    choices += '|single|eye-work|before-pixels|'+'|'.join(MULTIVIEW)
    parser.add_argument('specs', nargs='+', help=f'name:classic|native:desktop|xr[:{choices}]')
    args = parser.parse_args()
    for spec in args.specs:
        m = re.fullmatch(rf'([A-Za-z0-9_-]+):(classic|native):(desktop|xr)(?::({choices}))?', spec)
        if not m or (m[2] == 'classic' and m[4] not in (None,'grass-survey','profile','single')) or (m[4] == 'release' and m[3] != 'xr'):
            parser.error(spec)
        if m[4] == 'single' and (m[2],m[3]) != ('classic','xr'):
            parser.error(spec)
        if (args.shader_pairs or args.shader_validation) and (m[2] != 'native' or m[4] not in (*COMBINED,*opaque.LIVE,*tiles.LIVE,*gradients.LIVE,clears.TRIAL)):
            parser.error('shader pairs or validation require native early, quad, dual, wave, mask, opaque, order or tile')
        if args.fragment_probe and (m[2] != 'native' or m[4] not in (None,*COMBINED)):
            parser.error('fragment probe requires native off, early, quad, dual or wave')
        if args.gpu_profile and (m[2] != 'native' or m[4] not in ('reference', 'presurvey', 'placement', 'land', 'grass', 'both', 'alpha', *EARLY[:3], *QUAD[:2], 'dual', 'mask', *WAVE[:3], *opaque.LIVE,*tiles.LIVE,*gradients.LIVE,clears.TRIAL)):
            parser.error('profiling requires a native reference or non-diagnostic trial')
        run, vr = ROOT/'runs'/m[1], m[3] == 'xr'
        require(run.resolve() == run and not run.exists(), 'fresh private directory required')
        print('Launching', spec, flush=True)
        if m[2] == 'classic':
            classic(run, vr, m[4] == 'grass-survey', passes=m[4] == 'profile', single=m[4] == 'single')
        else:
            native_run(m[1], vr, m[4], args.gpu_profile, args.fragment_probe, args.shader_pairs, args.shader_validation)
        print('Complete', spec, flush=True)


if __name__ == '__main__':
    main()
