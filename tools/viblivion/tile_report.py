#!/usr/bin/env python3
"""Check same-draw pixels or attribute scissor costs in matched four-frame groups."""
import argparse
import csv
import json
from struct import Struct
import sys

from alpha_report import conditions
import bench_frames as metrics
from bench_frames import require
import bench_plan as plan
from merge_xr import FORK, ROOT, UPSTREAM
from paired_checks import native_script, render_thread
from paired_plan import preset, WINDOWS
from paired_report import report, export, NS
from replay_report import read_replays
from scene_report import intervals, summarize
from shader_pair_report import blocks, details, reference
from tile_checks import LIVE, draws, edge, receipts, summary, tile_ini

ROW = Struct('<QQIIII')


def proof(run,meta):
    require(meta['scenario'] == 'paired' and meta['tile'].endswith('-proof') and
            meta['fork'] == FORK and meta['upstream'] == UPSTREAM and
            meta['exit'] == 0 and not meta['profile'], 'tile replay required')
    template = (ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes() == tile_ini(preset(template,True,meta['vr']),meta), 'proof INI drift')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text,'RenderThread=1')
    require(' quit\n' in (run/'bin/Harness.log').read_text() and 'RT watchdog:' not in text, 'incomplete tile proof')
    size = plan.EYE if meta['vr'] else plan.DESKTOP
    rows = read_replays(text,size)
    require(all(r.pass_id == 405 and r.blend == 1 and r.program_bytes == 652 and not any(r[5:]) for r in rows),
            'tile mismatch or unrecognized draw')
    n = sum(r.ref_repeat is not None for r in rows)
    require(n and any(r.touched and r.ref_repeat is not None for r in rows), 'no visible repeated draw')
    expected = draws(*size,edge(meta['tile']))
    receipts(text,expected,len(rows)+n)
    return dict(pairs=len(rows), visible=sum(bool(r.touched) for r in rows), repeated=n,
                summary=summary(text,True,expected), samples=[r._asdict() for r in rows])


def decode(data,phase):
    require(phase in (1,2) and 0 < len(data) <= 32768*ROW.size and not len(data)%ROW.size, 'bad tile trace')
    result = {}
    for i, row in enumerate(ROW.iter_unpack(data),1):
        signature, indices, calls, eligible, split, extra = row
        require(indices >= calls >= eligible >= split and split <= extra <= split*63, 'bad tile counters')
        require(not reference(i,phase) or not split, 'tiled reference')
        result[i] = row
    return result


def compare(run,meta):
    report(run,shader_pairs=True)
    folder = run/'bin'
    start,_ = native_script((folder/'Harness.log').read_text(errors='replace'))
    _, presents, gpu = metrics.read_profiles(folder)
    phase = meta['shader_pairs']
    work = decode((folder/'tiles.bin').read_bytes(),phase)
    with (folder/'scene.bin').open('rb') as stream:
        times = intervals(stream)
    for name,(a,b) in WINDOWS.items():
        ids = [row[1] for row in metrics.window(presents,start+a*NS,start+b*NS)[1:]]
        list(summarize(times,ids,gpu))
        require(all(i in work and work[i][2] for i in ids),'missing grass draws')
        matched = []
        for group in blocks(ids):
            bad = ('pipelines_created','shaders_compiled','readbacks','ring_overflows')
            if len({work[i][:4] for i in group}) == 1 and not any(int(gpu[i][k]) for i in group for k in bad):
                matched.append(group)
        tested = [work[i] for g in matched for i in g if not reference(i,phase)]
        if name == 'road':
            require(tested and sum(r[4] for r in tested), 'no active tile work')
            n = draws(*(plan.EYE if meta['vr'] else plan.DESKTOP),edge(meta['tile']))
            require(all(r[3] == r[4] and r[5] == (n-1)*r[4] for r in tested), 'tile workload drift')
        for metric in ('grass','gpu_ms'):
            samples = {i:times[i][405] if metric == 'grass' else float(gpu[i][metric]) for i in ids}
            yield [run.name,meta['tile'],'xr' if meta['vr'] else 'desktop',phase,name,metric,
                   sum(r[4] for r in tested), sum(r[5] for r in tested), *details(matched,phase,samples)]


def timing_arm(meta, previous):
    require(not meta.get('profile') and not meta.get('validation'), 'diagnostic in timing matrix')
    if meta['engine'] == 'classic':
        return 'classic'
    require(meta['engine'] == 'native' and meta['options'] == 'RenderThread=1', 'unexpected renderer')
    if meta['binary'] == previous:
        require(not meta.get('tile'), 'trial on previous binary')
        return 'previous'
    mode = meta.get('tile')
    if not mode:
        return 'off'
    edge(mode)
    return 'proof' if mode.endswith('-proof') else 'candidate'


def check_matrix(entries):
    seen, positions, modes = set(), {}, set()
    for arm, meta, item in entries:
        vr = meta['vr']
        require((vr,arm) not in seen, 'duplicate comparison arm')
        seen.add((vr,arm))
        if arm in ('proof','candidate'):
            modes.add(meta['tile'].removesuffix('-proof'))
        if arm in ('classic','proof'):
            continue
        suffix = '+'+meta['tile'] if arm == 'candidate' else ''
        require(item['options'] == 'RenderThread=1'+suffix, 'mixed comparison arm')
        require(positions.setdefault(vr,item['positions']) == item['positions'], 'native camera drift')
    required = ('classic','previous','off','candidate','proof')
    require(seen == {(vr,arm) for vr in (True,False) for arm in required}, 'incomplete timing matrix')
    require(len(modes) == 1 and modes <= set(LIVE), 'inconsistent candidate or proof size')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--proof',action='store_true')
    modes.add_argument('--timings',action='store_true',help='require paired controls and both proofs')
    modes.add_argument('--conditions',action='store_true',help='report positions and telemetry for those timings')
    parser.add_argument('names',nargs='+')
    args = parser.parse_args()
    timings = args.timings or args.conditions
    previous = plan.digest(ROOT/'Oblivion.dual') if timings else None
    checks, results, shared, launches, entries = {}, [], {}, [], []
    for name in args.names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
        meta = json.loads((run/'meta.json').read_text())
        launches.append((meta['started'],meta['finished']))
        require(meta['assets'] == plan.digest(ROOT/'assets.json'), 'different assets')
        arm = timing_arm(meta,previous) if timings else None
        if arm != 'classic':
            require(meta['binary'] == plan.digest(run/'bin/Oblivion'), 'different executable')
            if arm != 'previous':
                require(shared.setdefault('binary',meta['binary']) == meta['binary'], 'trial executable drift')
            for field in ('kernel','cpu','files','runtime','shaders','glyphs','plan','paired_plan','runner'):
                require(shared.setdefault(field,meta[field]) == meta[field],field+' drift')
        item = None
        if args.proof or arm == 'proof':
            checks[name] = proof(run,meta)
        elif timings:
            item = report(run)
            results.append(item)
        else:
            results.extend(compare(run,meta))
        if timings:
            entries.append((arm,meta,item))
    launches.sort()
    require(all(a < b for a,b in launches) and all(a[1] < b[0] for a,b in zip(launches,launches[1:])),
            'overlapping launches')
    if timings:
        check_matrix(entries)
        for arm, _, item in entries:
            if arm == 'previous':
                item['options'] += '+previous'
        (conditions if args.conditions else export)(results,sys.stdout)
    elif args.proof:
        print(json.dumps(checks,indent=2))
    else:
        out = csv.writer(sys.stdout,lineterminator='\n')
        out.writerow(('run variant mode phase window metric splits extra_draws blocks reference_mean reference_worst '
                      'candidate_mean candidate_worst mean_delta_ms median_delta_ms faster_blocks').split())
        out.writerows(results)


if __name__ == '__main__':
    main()
