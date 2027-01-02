#!/usr/bin/env python3
"""Check same-draw opaque replays or matched-presentation blocks. No installed game."""
import argparse
import csv
import json
import sys

import bench_frames as metrics
import bench_plan as plan
from bench_frames import require
from merge_xr import FORK, ROOT, UPSTREAM
from opaque_checks import PROOFS,compare,settings
from paired_checks import native_script, render_thread
from paired_plan import WINDOWS,preset
from paired_report import report,NS
from scene_report import intervals,summarize
from shader_pair_report import WORK, CAPACITY, blocks, details, reference


def proof(run,meta):
    require(meta['fork']==FORK and meta['upstream']==UPSTREAM and meta['opaque'] in PROOFS and
            meta['scenario']=='paired' and not meta['profile'] and meta['exit']==0,'failed blend proof')
    template=(ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes()==settings(preset(template,True,meta['vr']),meta),'changed proof ini')
    log=(run/'stdout.log').read_text(errors='replace')
    render_thread(log,'RenderThread=1')
    require(' quit\n' in (run/'bin/Harness.log').read_text() and 'RT watchdog:' not in log,'incomplete blend proof')
    return compare(log,plan.EYE if meta['vr'] else plan.DESKTOP,meta['opaque']=='order-proof',
                   meta['opaque'].startswith('depth-'),meta['opaque'] in ('depth-equal-proof','depth-near-proof'),
                   meta['opaque']=='depth-near-proof')


def decode(data,phase):
    require(phase in (1,2) and 0<len(data)<=CAPACITY*64 and not len(data)%64,'invalid grass trace')
    output={}
    it=WORK.iter_unpack(data)
    for frame,(total,eligible) in enumerate(zip(it,it),1):
        ref=reference(frame,phase)
        for signature,indices,draws,originals,special,reserved in (total,eligible):
            require(not reserved and indices>=draws*3 and indices%3==0 and (draws or not (signature or indices)),
                    'bad grass draw')
            require(originals==(draws if ref else 0),'wrong control or active blend')
        require(not total[4] and eligible[4]==(0 if ref else eligible[2]),'incorrect trial schedule')
        require(total[2]>=eligible[2] and total[1]>=eligible[1],'unexpected eligible draws')
        output[frame]=total[:3]+eligible[:3]
    return output


def paired(run,meta):
    report(run,shader_pairs=True)
    folder=run/'bin'
    start,_=native_script((folder/'Harness.log').read_text(errors='replace'))
    _,presents,gpu=metrics.read_profiles(folder)
    phase=meta['shader_pairs']
    work=decode((folder/'opaque.bin').read_bytes(),phase)
    with (folder/'scene.bin').open('rb') as stream:
        times=intervals(stream)
    for name,(a,b) in WINDOWS.items():
        ids=[r[1] for r in metrics.window(presents,start+a*NS,start+b*NS)[1:]]
        list(summarize(times,ids,gpu))
        require(all(i in work and work[i][2] for i in ids),'missing grass draws')
        groups=blocks(ids)
        bad=('pipelines_created','shaders_compiled','readbacks','ring_overflows')
        same=[g for g in groups if len({work[i] for i in g})==1 and
              not any(int(gpu[i][k]) for i in g for k in bad)]
        if name=='road':
            require(same and sum(work[g[0]][5] for g in same),'no comparable road draws')
        for label,selected in (('all',groups),('matched',same)):
            tests=[work[i] for g in selected for i in g if not reference(i,phase)]
            extra=('gpu_scene','main_cpu_ms','worker_cpu_ms','draws') if meta['opaque'].startswith('depth-') else ()
            for metric in ('grass','gpu_ms',*extra):
                values={i:times[i][405] if metric=='grass' else float(gpu[i][metric]) for i in ids}
                require(all(0<value<float('inf') for value in values.values()), 'missing '+metric)
                yield [run.name,phase,name,label,metric,sum(r[2] for r in tests),sum(r[5] for r in tests),
                       *details(selected,phase,values)]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pairs',action='store_true')
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    shared,launches,rows={},[],[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        meta=json.loads((run/'meta.json').read_text())
        require(meta['binary']==plan.digest(run/'bin/Oblivion') and
                meta['assets']==plan.digest(ROOT/'assets.json'),'changed build or assets')
        for key in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner','opaque'):
            require(shared.setdefault(key,meta[key])==meta[key],key+' drift')
        launches.append((meta['started'],meta['finished']))
        if args.pairs:
            rows.extend(paired(run,meta))
        else:
            rows.append([name,*proof(run,meta)])
    launches.sort()
    require(all(a<b for a,b in launches) and all(a[1]<b[0] for a,b in zip(launches,launches[1:])),'overlap')
    out=csv.writer(sys.stdout,lineterminator='\n')
    if args.pairs:
        out.writerow(('run,phase,scene,group,metric,draws,selected,blocks,mean_a,max_a,mean_b,max_b,'
                      'delta,median,faster').split(','))
    out.writerows(rows)


if __name__=='__main__':
    main()
