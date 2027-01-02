#!/usr/bin/env python3
"""Compare isolated runs. Score complete loop or stereo intervals only."""

import argparse
import csv
import json
from pathlib import Path
import sys

import bench_frames as metrics
from bench_frames import require
from vegetation_checks import activation, probe_ini, pair_ini, coverage_ini, dual_ini, wave_ini, mask_ini, selected
import bench_native
import multiview_report
import tile_checks as tiles
import opaque_checks as opaque
import post_checks as post
import gradient_checks as gradients
import clear_checks as clears
import bench_plan as plan
import bench_report
from merge_xr import FORK, ROOT, UPSTREAM
from geometry_checks import counters
from paired_checks import native_script, render_thread, classic_script
import paired_plan as pair
from paired_run import align, classic_args, gamescope, PLUGINS, classic_observers
import frames
import stereo

NS = 10**9


def score(rows, start, end):
    selected = metrics.window(rows, start, end)
    if selected[0][0] < start:
        selected = selected[1:]
    require(len(selected) >= 3, 'short interval stream')
    return metrics.frames(selected)


def check_materials(meta, text, options, vr):
    trial = selected(meta)
    if trial:
        require(not trial.endswith('-proof') and not meta.get('reference') and options == 'RenderThread=1',
                'diagnostic or mixed vegetation run')
        activation(text, trial)
        options += '+' + trial
    else:
        require(not any(k+'Stage ' in text for k in ('Early','Fog','Quad','Dual','Wave','Mask')), 'unexpected active vegetation shader')
    gradient=meta.get('gradient')
    gradients.activation(text,gradient,meta.get('shader_pairs',0))
    if gradient:
        require(options=='RenderThread=1','mixed grass trials')
        options+='+'+gradient
    require(not meta.get('mirror') and 'MirrorProof ' not in text,'mirror readback in timings')
    options=clears.activation(meta,text,options)
    if meta.get('opaque'):
        require(meta['opaque'] in opaque.LIVE and options=='RenderThread=1','diagnostic or mixed opaque run')
        opaque.stats(text,False,meta.get('shader_pairs',0),meta['opaque'] in ('order','order-count'),
                     meta['opaque'].startswith('depth-'),meta['opaque'] in ('depth-equal','depth-near','depth-near-count'))
        options += '+'+meta['opaque']
    else:
        require(not any(tag in text for tag in ('OpaqueStats','OrderActive','DepthSeed','DepthEqual','DepthView')),
                'unexpected grass experiment')
    if meta.get('tile'):
        size = plan.EYE if vr else plan.DESKTOP
        tiles.summary(text,False,tiles.draws(*size,tiles.edge(meta['tile'])))
        options += '+'+meta['tile']
    else:
        require('TileSummary' not in text, 'unexpected tile draw')
    if meta.get('alpha'):
        require(meta['alpha'] == 'alpha' and not meta.get('reference') and options == 'RenderThread=1',
                'diagnostic or mixed alpha run')
        options += '+alpha'
    return options


def native(run, meta, *, battery=False):
    folder, vr, profile = run/'bin', meta['vr'], meta['profile']
    require(meta['fork'] == FORK and meta['upstream'] == UPSTREAM and meta['scenario'] == 'paired',
            'unreviewed merge')
    require(meta.get('exit') == 0 and not meta.get('validation'), 'failed or diagnostic launch')
    options = meta['options']
    command = align(bench_native.command(ROOT, Path('RUN'), vr), vr)
    command[-1:-1] = ['--setenv', 'VIBLIVION_OPT', options]
    if meta.get('grass_fixed'):
        command[-1:-1] = ['--setenv', 'OBNG_GRASS_FIXED', '1']
    if meta.get('grass_survey'):
        command[-1:-1] = ['--setenv', 'OBNG_GRASS_SURVEY', '2' if vr else '1']
    require(meta['command'] == command and plan.digest(folder/'Oblivion') == meta['binary'], 'launcher or binary')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text, options)
    active = 'GrassPlacement relative table active' in text
    require(active == meta.get('placement',False) and 'GrassPlacement fallback' not in text, 'placement activation')
    if active:
        require(options == 'RenderThread=1' and not any(meta.get(k) for k in
                ('presurvey','reference','previous','geometry','alpha','early','quad','tile','dual','wave','release')),
                'uncontrolled placement trial')
        options += '+placement'
    release = meta.get('release', False)
    require(text.count('Bench: stereo release after both eyes') == int(release), 'stereo release mismatch')
    geometry = {}
    options = check_materials(meta,text,options,vr)
    if meta.get('presurvey'):
        require(meta['binary'] == plan.digest(ROOT/'Oblivion.pre-survey') and options == 'RenderThread=1'
                and not (meta.get('previous') or meta.get('reference') or meta.get('geometry')
                         or meta.get('grass_survey')), 'pre-survey control drift')
        options += '+presurvey'
    if meta.get('previous'):
        require(meta['binary'] == plan.digest(ROOT/'Oblivion.alpha') and options == 'RenderThread=1'
                and not (profile or meta.get('reference') or meta.get('geometry')), 'previous binary drift')
        options += '+previous'
    if meta.get('reference'):
        require(meta['binary'] == plan.digest(ROOT/'Oblivion.preport') and not meta.get('geometry'), 'reference drift')
        options += '+reference'
    if meta.get('geometry'):
        require(meta['geometry'] in ('land', 'grass', 'both'), 'diagnostic geometry run')
        geometry = counters(text, meta['geometry'])
        options += '+' + meta['geometry']
    if release:
        require(options == 'RenderThread=1' and vr, 'release requires the render thread and XR')
        options += '+release'
    _, shown = bench_report.renderer(folder, vr, profile, mirror_size="4036x3376" if vr else "1280x800")
    options, draws = multiview_report.activation(run,meta,options)
    require((folder/'eye-work.bin').is_file()==bool(meta.get('eye_work')),'missing or unexpected eye trace')
    if meta.get('before-pixels'):
        require(vr and not profile and options=='RenderThread=1' and
                meta['binary']==plan.digest(ROOT/'Oblivion.before-pixels'),'wrong pixel control')
        options += '+before-pixels'
    if meta.get('eye_work'):
        require(vr and profile and options=='RenderThread=1','standalone eye profile required')
        options += '+eye-work'
    t, positions = native_script((folder/'Harness.log').read_text(errors='replace'))
    game = metrics.trace(folder/'game.bin')
    require(meta['started'] < game[0][0] < t < game[-1][0] < meta['finished'], 'mismatched timeline')
    eyes = metrics.trace(folder/'stereo.bin') if vr else None
    if vr:
        require(len(eyes) == shown and eyes[0][1] == 1, 'incomplete eye pairs')
    profiles = metrics.read_profiles(folder) if profile else None
    host = metrics.read_host(run, t+22*NS, t+68*NS, battery=battery)
    scenes = {}
    for name, (a, b) in pair.WINDOWS.items():
        lo, hi = t+a*NS, t+b*NS
        counts = metrics.participation(metrics.window(game, lo, hi))
        require(counts['targets']['max'] == 0, 'unexpected combat')
        row = dict(game=score(game, lo, hi), host=metrics.host_stats(host, lo, hi))
        if vr:
            row['stereo'] = score(eyes, lo, hi)
            if draws:
                row['multiview'] = multiview_report.summary(draws,lo,hi,row['stereo']['n'])
            require(abs(row['stereo']['n']-row['game']['n']) <= 2, 'missing pairs')
        if profile:
            row.update(metrics.profile_stats(profiles, lo, hi))
        scenes[name] = row
    return dict(options=options, positions=positions, scenes=scenes, pairs=shown, geometry=geometry)


def deliveries(cpu, records, lo, hi):
    frames_by_id = {}
    points = []
    for frame in records:
        pid = int(frame['present_id'])
        require(pid not in frames_by_id, 'duplicate stereo frame')
        frames_by_id[pid] = frame
    previous = None
    for event in cpu:
        if event['event_type'] != 'present':
            continue
        tick = stereo.ticks(event)[1]
        pid = int(event['present_id'])
        require(not points or tick*100 > points[-1][0], 'unordered presents')
        points.append((tick*100, pid))
        if lo <= tick <= hi:
            frame = frames_by_id.get(pid)
            require(frame and event['status'] == frame['status'] == '0' and frame['delivered_mode'] == 'world_dual',
                    'invalid delivered pair')
            require(previous is None or pid == previous+1, 'missed stereo interval')
            previous = pid
    return score(points, lo*100, hi*100)


def classic_vr(slot, log, single=False):
    summary = (slot/'summary.md').read_text(errors='replace')
    label, hz = stereo.headset(summary, log)
    require('4036x3376 an eye' in label and hz == 90 and float(label.split('IPD ')[1].split()[0]) == 63,
            'unexpected headset')
    capture, cpu, records, _ = stereo.read_capture(slot, cpu_only=True)
    rate = capture['qpc_frequency']
    scenes = {}
    for name in pair.WINDOWS:
        lo, hi = stereo.bounds(capture, log, name+':'+name+'end', 4, 12)
        passes, totals = stereo.analyze(cpu, records, None, rate, lo, hi)
        require(passes == (1 if single else 2), 'unexpected number of world passes per stereo pair')
        pair_stats = deliveries(cpu, records, lo, hi)
        require(abs(pair_stats['n']-len(totals['interval'])) <= 1, 'stereo interval mismatch')
        scenes[name] = dict(stereo=pair_stats, pose=metrics.describe(totals['interval']))
    return rate, scenes


def classic_desktop(slot, bounds):
    rate, data, _, _ = frames.read_run(slot, True, '1280x800')
    game = [(f.end*100, 1-f.menu, f.targeting, f.active) for f in data]
    scenes = {}
    for name, (lo, hi) in bounds.items():
        rows = metrics.window(game, lo, hi)
        require(all(r[1] and r[2] == 0 for r in rows), 'unexpected menu or combat')
        scenes[name] = dict(game=score(game, lo, hi))
    return rate, scenes


def classic(run, meta, *, battery=False):
    slot, = run.glob('scenario/*-slot*')
    vr = meta['vr']
    require(meta['command'] == classic_args(run, vr, meta.get('grass_survey'), bool(meta.get('grass_fixed')), meta.get('grass_format',1), meta.get('pass_profile',False)) and
            meta.get('wrapper') == plan.digest(plan.HERE/'paired_classic.py'), 'classic command drift')
    args = (slot/'launch.txt').read_text().splitlines()[1].split()
    require(args[1:args.index('--')+1] == gamescope(vr), 'unexpected nested display')
    require(not list(slot.glob('*-game.png')), 'screenshot overhead')
    single = meta.get('single', False)
    require((run/'scenario.txt').read_text() == pair.hand_script(vr, single), 'changed hand script')
    require(plan.digest(run/'loadorder.txt') == plan.digest(plan.PLUGINS), 'plugin order')
    require(meta['files'] == {p.name: plan.digest(p) for p in PLUGINS+classic_observers(vr,meta.get('grass_survey'),bool(meta.get('grass_fixed')),meta.get('grass_format',1))},
            'different controls or OBNG binary')
    plugin = (slot/'plugin-logs/OBNG.log').read_text(errors='replace')
    require(all(line in plugin for line in ['OBNG 1 - xOBSE 22, Oblivion 010201A0, editor=0',
                                             'AttachBoundReuse: reuse', 'TerrainLayer: mode 2',
                                             'AssetOptimizer: startup checked']), 'missing OBNG controls')
    require(('Probe: GPU passes on - one frame of 5 stamped' in plugin) == meta.get('pass_profile',False),
            'OBNG timestamp observer mismatch')
    log = (slot/'OBVR.log').read_text(errors='replace')
    if single:
        require('Resolution: single-pass stereo - the frame was created at 8072x3376' in log and
                'Single-pass stereo: OBNG took the eyes ok (0)' in log and
                'Dynamic resolution: off' in log and 'Route: stereo draw on, eyes 2' in plugin,
                'unconfirmed full-size OBNG single pass')
    bounds, positions = classic_script(log)
    if vr:
        require(meta['exit'] == 0, 'classic VR exit')
        rate, scenes = classic_vr(slot, log, single)
    else:
        require(meta['exit'] in (0, 1), 'classic desktop exit')
        rate, scenes = classic_desktop(slot, bounds)
    require(rate == 10**7, 'unexpected Proton QPC frequency')
    host = metrics.read_host(run, bounds['market'][0], bounds['road'][1], battery=battery)
    for name, (lo, hi) in bounds.items():
        scenes[name]['host'] = metrics.host_stats(host, lo, hi)
    return dict(options='OBNG+SPS' if single else 'OBNG', positions=positions, scenes=scenes)


def report(run, *, battery=False, fragments=False, shader_pairs=False, coverage=False, survey=False, post_trace=False):
    require(not (run/'bin/gradient-bindings.bin').exists(),'shadow readback in timings')
    require((run/'bin/coverage.bin').is_file() == coverage, 'keep sample-count replays out of timings')
    meta = json.loads((run/'meta.json').read_text())
    require(meta.get('post_trace',False)==post_trace==(run/'bin/post.bin').is_file(), 'separate post timings')
    has_survey = (run/'bin/OBNGGrass.log').exists() or any(run.glob('scenario/*-slot*/plugin-logs/OBNGGrass.log'))
    require(has_survey == survey == meta.get('grass_survey',False), 'keep grass replays out of timings')
    path = (run if meta['engine']=='classic' else run/'bin')/'OBNGFixed.bin'
    require(path.exists() == bool(meta.get('grass_fixed')), 'unexpected packet')
    if path.exists():
        require(survey and plan.digest(path) == meta['grass_fixed'], 'unverified replay')
    tile = bool(meta.get('tile'))
    clear=bool(meta.get('clear'))
    require((run/'bin/clear-frames.bin').is_file()==(shader_pairs and clear),'unexpected clear trace')
    blend = bool(meta.get('opaque'))
    require((run/'bin/opaque.bin').is_file()==(shader_pairs and blend),'unexpected blend trace')
    require((run/'bin/shader-pairs.bin').is_file() == (shader_pairs and not tile and not blend and not clear), 'keep interleaved frames out of timings')
    require((run/'bin/tiles.bin').is_file() == (tile and meta['profile']), 'unexpected tile profile')
    require((run/'bin/fragments.bin').is_file() == fragments, 'keep depth replays out of timings')
    require(meta['assets'] == plan.digest(ROOT/'assets.json'), 'different assets')
    vr, profile = meta['vr'], meta.get('profile', False)
    template = ROOT/'input/Oblivion_default.ini'
    require(plan.digest(template) == plan.INI_SHA, 'different retail template')
    ini = pair.preset(template.read_bytes(), meta['engine'] == 'native', vr, profile, meta.get('release', False),
                      meta.get('geometry'), meta.get('alpha'), meta.get('early'), meta.get('fog'), meta.get('quad'))
    if post_trace:
        ini=post.settings(ini,meta)
    if meta.get('multiview'):
        ini = plan.apply_settings(ini,{'VR':dict(bVulkanMultiview=1,bMultiviewTrace=1,bMultiviewProof=0)})
    if meta.get('eye_work'):
        ini = plan.apply_settings(ini,{'VR':{'bBenchEyeCost':1}})
    if meta.get('placement'):
        require(meta['engine']=='native','native placement only')
        ini = plan.apply_settings(ini,{'Display':{'bBenchGrassPlacement':1}})
    if meta.get('mask'):
        ini = mask_ini(ini, meta)
    if meta.get('wave'):
        ini = wave_ini(ini, meta)
    if meta.get('dual'):
        ini = dual_ini(ini, meta)
    require(coverage == meta.get('coverage', False), 'coverage metadata drift')
    if coverage:
        ini = coverage_ini(ini, meta)
    require(shader_pairs == ('shader_pairs' in meta), 'shader pair metadata drift')
    if clear:
        ini=clears.settings(ini,meta)
    elif meta.get('gradient'):
        ini=gradients.settings(ini,meta)
    elif blend:
        require(fragments==(meta['opaque'] in opaque.COUNTERS),'keep invocation counters separate')
        ini = opaque.settings(ini,meta)
    elif tile:
        ini = tiles.tile_ini(ini,meta)
    elif shader_pairs:
        ini = pair_ini(ini, meta)
    if meta.get('fragment_probe'):
        require(fragments, 'fragment probe cannot be scored as timing')
        ini = probe_ini(ini, meta)
    require((run/'start.ini').read_bytes() == ini, 'quality or schedule drift')
    data = {'classic': classic, 'native': native}[meta['engine']](run, meta, battery=battery)
    return dict(name=run.name, vr=vr, profile=profile or meta.get('pass_profile',False), **data)


def export(results, output):
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow('run mode options profile scene n fps mean_ms p95_ms p99_ms worst_ms over90 over60 gpu_busy_pct rss_mib'.split())
    for item in results:
        vr = item['vr']
        for name, row in item['scenes'].items():
            stats, host = row['stereo' if vr else 'game'], row['host']
            writer.writerow([item['name'], 'xr' if vr else 'desktop', item['options'], int(item['profile']),
                             name, stats['n'], *(f'{stats[k]:.3f}' for k in ('fps', 'mean', 'p95', 'p99', 'worst')),
                             stats['over90'], stats['over60'], round(host['gpu_busy_percent']['mean'], 1),
                             round(host['VmRSS']['mean']/1024, 1)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--battery', action='store_true', help='require battery power in every timed sample')
    parser.add_argument('--json', action='store_true')
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    require(len(set(args.names)) == len(args.names), 'duplicate runs')
    results = [report(ROOT/'runs'/name, battery=args.battery) for name in args.names]
    if args.json:
        print(json.dumps(results, indent=2))
    else:
        export(results, sys.stdout)


if __name__ == '__main__':
    main()
