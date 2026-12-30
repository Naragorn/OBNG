#!/usr/bin/env python3
"""Reject failed or mixed native runs before reporting any window."""

import argparse
import csv
import sys
import json
from pathlib import Path
import re

import bench_plan as plan
from bench_frames import (frames, host_stats, participation, profile_stats, read_host, read_profiles,
                          require, trace, window)
from bench_native import ROOT, command
from combat_probe import REVISION


MARKET = (32309, 69784, 3511, 7, 17)
ROAD = (-108021, -8487, 7115, -27, -3)


def script(log, stress=False):
    require('Compiled script not saved!' not in log and 'Expected end of line' not in log,
            'script compilation error')
    lines = [line.split(' ', 1) for line in log.splitlines() if re.match(r'^\d+\.\d+ ', line)]
    marks = [float(t) for t, msg in lines if msg == 'in world']
    require(len(marks) == 1 and any(msg == f"load '{plan.SAVE}': started" for t, msg in lines), 'load failed')
    origin = marks[0]
    quit_times = [float(t) for t, msg in lines if msg == 'quit']
    require(len(quit_times) == 1 and -.01 <= quit_times[0]-origin-(plan.STRESS_QUIT if stress else plan.QUIT) <= 2,
            'no scheduled quit')
    dispatched = []
    anchors = []
    previous = ''
    for t, msg in lines:
        if msg.startswith('console: '):
            dispatched.append((float(t)-origin, msg[9:]))
            if msg == 'console: Heading 0':
                match = re.fullmatch(r'player at (-?\d+) (-?\d+) (-?\d+) \(cell (-?\d+),(-?\d+)\) heading 0', previous)
                require(match, 'missing viewpoint')
                anchors.append(tuple(map(int, match.groups())))
        previous = msg
    require(len(dispatched) == len(plan.commands(stress)), 'incomplete schedule')
    for (delta, text), (target, cmd) in zip(dispatched, plan.commands(stress)):
        require(text == cmd and -.01 <= delta-target <= (6 if cmd.startswith(('cow ', 'coc ')) else 2),
                f'wrong or late dispatch {cmd} at {delta:.3f}')
    for point, expected in zip(anchors, (MARKET, MARKET, ROAD, ROAD), strict=True):
        require(point[3:] == expected[3:] and max(abs(x-y) for x, y in zip(point[:3], expected[:3])) <= 96,
                f'viewpoint drift: {anchors}')
    require(re.findall(r'con: GameSetting iNumberActorsInCombatPlayer >> (\d+)', log) == (['200'] if stress else []),
            'combat cap readback failed')
    require(re.findall(r'con: set global >> (\d+\.\d+)', log) == ['12.00', '0.00']*2,
            'time settings missing')
    require('timed out' not in log and 'god mode on' in log, 'harness failure')
    return round(origin*1e9)


def validate_stereo(folder, text):
    xr = (folder/'standin-xr.log').read_text()
    totals = re.findall(r'instance destroyed: (\d+) frames waited for, (\d+) begun, (\d+) ended, '
                        r'(\d+) of them shown, 0 calls refused', xr)
    require('REFUSED' not in xr and 'OpenXR: session focused' in text and
            'OpenXR: two swapchains of 4036x3376' in text and
            'VR: stand-in OpenXR runtime 0.1.0 headset, 4036x3376 an eye' in text and
            xr.count('swapchain 4036x3376,') == 2 and
            'OpenXR: off' not in text and 'nothing is shown' not in text and
            not re.search(r'OpenXR: .*failed', text), 'XR fallback or invalid layers')
    require(len(totals) == 1 and len(set(totals[0])) == 1, 'incomplete OpenXR lifecycle')
    return int(totals[0][0])


def renderer(folder, vr, profile, mirror_size=None):
    text = (folder/'RHI.log').read_text(errors='replace')
    size, mirror = ('4036x3376', '956x800') if vr else ('1280x800', '1280x800')
    require(f'Vulkan: device created, back buffer {size} ' in text and
            f'Vulkan: swapchain {mirror_size or mirror},' in text and 'RADV VANGOGH' in text, 'wrong renderer')
    require('VK_ERROR' not in text and 'VK_ERROR' not in (folder.parent/'stdout.log').read_text(errors='replace'),
            'Vulkan error')
    require('Vulkan: device and instance destroyed for exit' in text, 'incomplete Vulkan shutdown')
    require(profile == ('Vulkan: frame profiler on' in text), 'profiler mode')
    for name in ('FPSPhases.csv', 'VkProfile.csv', 'present.bin'):
        require((folder/name).exists() == profile, name)
    for name in ('standin-xr.log', 'stereo.bin'):
        require((folder/name).exists() == vr, name)
    if not vr:
        require('VR:' not in text and 'OpenXR:' not in text, 'unexpected stereo path')
    return next(line for line in text.splitlines() if 'Vulkan: GPU ' in line), validate_stereo(folder, text) if vr else 0


def scene(game, stereo, host, profiles, name, start, end):
    rows = window(game, start, end)
    result = dict(game=frames(rows), **participation(rows), host=host_stats(host, start, end))
    if name == 'wave':
        # A fixed stimulus cannot guarantee AI decisions. Keep failed
        # participation visible without disqualifying the two other scenes.
        result['qualified_50'] = result['targets']['min'] >= 50
    else:
        require(result['targets']['max'] == 0, 'combat before the wave')
    if stereo:
        shown = frames(window(stereo, start, end))
        require(abs(shown['n']-result['game']['n']) <= 2, 'missing eye pairs')
        result['stereo'] = shown
    if profiles:
        result.update(profile_stats(profiles, start, end))
        require(abs(result['cpu']['ai']['n']-result['game']['n']) <= 2, 'missing phase rows')
    return result


def report(run, meta):
    require(meta.get('exit') == 0 and meta['fork'] == REVISION, 'unverified binary or exit')
    folder = run/'bin'
    vr, profile = meta['vr'], meta['profile']
    stress = 'scenario' not in meta and meta['obng'].startswith('73131d0')
    require(stress or meta.get('scenario') == 'market-road', 'unknown scenario')
    require(meta['command'] == command(ROOT, Path('RUN'), vr), 'launcher or XR settings drift')
    require(plan.digest(folder/'Oblivion') == meta['binary'] and plan.digest(run/'start.ini') == meta['ini'],
            'changed binary or INI')
    template = folder/'Oblivion_default.ini'
    require(plan.digest(template) == plan.INI_SHA and (run/'start.ini').read_bytes() ==
            plan.preset(template.read_bytes(), vr, profile, stress), 'wrong preset')
    renderer_name, shown = renderer(folder, vr, profile)
    t = script((folder/'Harness.log').read_text(errors='replace'), stress)
    game = trace(folder/'game.bin')
    require(meta['started'] < game[0][0] < t < game[-1][0] < meta['finished'], 'mismatched timeline')
    stereo = trace(folder/'stereo.bin') if vr else None
    if vr:
        require(len(stereo) == shown and stereo[0][1] == 1, 'wrong stereo count')
    profiles = read_profiles(folder) if profile else None
    host = read_host(run, t+20_000_000_000, t+(90 if stress else 64)*10**9)
    scenes = {name: scene(game, stereo, host, profiles, name, t+a*10**9, t+b*10**9)
              for name, (a, b) in (plan.STRESS_WINDOWS if stress else plan.WINDOWS).items()}
    return dict(name=run.name, vr=vr, profile=profile, renderer=renderer_name, pairs=shown,
                start_to_world_s=(t-meta['started'])*1e-9, scenes=scenes)


def compatible(baseline, candidate):
    for k in ('fork', 'kernel', 'cpu', 'files', 'runtime', 'binary', 'assets', 'shaders', 'glyphs', 'plan', 'runner'):
        require(candidate[k] == baseline[k], f'changed {k}')


def series(runs, require_fifty=False):
    require(len(set(runs)) == len(runs), 'duplicated run')
    results = []
    control = None
    for run in runs:
        meta = json.loads((run/'meta.json').read_text())
        if control is None:
            control = meta
        compatible(control, meta)
        item = report(run, meta)
        if require_fifty:
            require(item['scenes'].get('wave', {}).get('qualified_50'), f'{run.name}: fewer than 50 active targets')
        results.append(item)
    return results


def csv_rows(runs):
    # Keep one metric per line. A CPU phase and a GPU query need not have
    # the same sample count. FPS and misses only apply to interval rows.
    for run in runs:
        mode = 'xr' if run['vr'] else 'desktop'
        for scene_name, scene_row in run['scenes'].items():
            evidence = [run['name'], mode, int(run['profile']), scene_name,
                        scene_row.get('qualified_50', ''), run['pairs']]
            for kind in ('game', 'stereo', 'host', 'cpu', 'vk'):
                if kind not in scene_row:
                    continue
                group = scene_row[kind]
                entries = {'interval_ms': group} if kind in ('game', 'stereo') else group
                for metric, stats in entries.items():
                    yield [*evidence, kind, metric, stats['n'],
                           *(f"{stats[k]:.6f}" for k in ('mean', 'p95', 'p99', 'worst')),
                           f"{stats['fps']:.6f}" if 'fps' in stats else '',
                           stats.get('over60', ''), stats.get('over90', '')]


def export_csv(results, stream):
    writer = csv.writer(stream, lineterminator='\n')
    writer.writerow(['run', 'mode', 'profile', 'scene', 'qualified_50', 'session_pairs', 'source',
                     'metric', 'samples', 'mean', 'p95', 'p99', 'worst', 'fps', 'over60', 'over90'])
    writer.writerows(csv_rows(results))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    output = parser.add_mutually_exclusive_group()
    output.add_argument('--json', action='store_true')
    output.add_argument('--csv', action='store_true')
    parser.add_argument('--require-fifty', action='store_true', help='require at least 50 PC targets throughout')
    args = parser.parse_args()
    results = series([ROOT/'runs'/name for name in args.names], args.require_fifty)
    if args.csv:
        return export_csv(results, sys.stdout)
    if args.json:
        print(json.dumps(results, indent=2, allow_nan=False))
        return
    print('run mode profile scene stream n fps mean_ms p95_ms p99_ms worst_ms over60 over90 targets_min/mean/max')
    for run in results:
        for name, row in run['scenes'].items():
            for kind in ('game', 'stereo'):
                if kind not in row:
                    continue
                frame, targets = row[kind], row['targets']
                label = name if row.get('qualified_50', True) else 'wave<50-diagnostic'
                print(run['name'], 'xr' if run['vr'] else 'desktop', run['profile'], label, kind, frame['n'],
                      *(f'{frame[k]:.2f}' for k in ('fps', 'mean', 'p95', 'p99', 'worst')),
                      frame['over60'], frame['over90'],
                      f"{targets['min']}/{targets['mean']:.2f}/{targets['max']}")


if __name__ == '__main__':
    main()
