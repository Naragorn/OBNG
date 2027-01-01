#!/usr/bin/env python3
"""Compare clear behaviour and GPU cost under the same ordered transitions."""
import argparse
import csv
import json
from math import isfinite
import sys

import bench_frames as metrics
from bench_frames import require
import bench_plan as plan
from clear_checks import CATEGORIES,PROOF,counters,decode,replays,settings
from merge_xr import ROOT,FORK,UPSTREAM
from paired_checks import native_script, render_thread
from paired_plan import WINDOWS,preset
from paired_report import report,NS
from shader_pair_report import blocks,details,reference


def summarize(ids,work,gpu,phase):
    groups=blocks(ids)
    require(set(ids)<=work.keys() and set(ids)<=gpu.keys(),'missing clear samples')
    bad=('pipelines_created','shaders_compiled','readbacks','ring_overflows')
    matched=[g for g in groups if len({work[i] for i in g})==1 and sum(work[g[0]][1:]) and
             not any(int(gpu[i][col]) for i in g for col in bad)]
    require(matched,'no matched clear blocks')
    for label,chosen in (('all',groups),('matched',matched)):
        for name in (*CATEGORIES,'ms'):
            index=0 if name=='ms' else CATEGORIES.index(name)+1
            targets=[work[i] for g in chosen for i in g if not reference(i,phase)]
            count=sum(row[index] if index else sum(row[1:]) for row in targets)
            values={i:float(gpu[i]['gpu_'+name]) for i in ids}
            require(all(isfinite(ms) and ms>=0 for ms in values.values()),'invalid GPU time')
            yield [label,'gpu_'+name,count,*details(chosen,phase,values)]


def rows(run,meta):
    phase=meta['shader_pairs']
    receipt=counters((run/'stdout.log').read_text(errors='replace'),phase)
    result=report(run,shader_pairs=True)
    folder=run/'bin'
    work=decode((folder/'clear-frames.bin').read_bytes(),phase,receipt)
    start,_=native_script((folder/'Harness.log').read_text(errors='replace'))
    _,presents,gpu=metrics.read_profiles(folder)
    for name,(a,b) in WINDOWS.items():
        ids=[r[1] for r in metrics.window(presents,start+a*NS,start+b*NS)[1:]]
        for row in summarize(ids,work,gpu,phase):
            yield [run.name,'xr' if result['vr'] else 'desktop',phase,name,*row]


def proof(run,meta):
    require(meta['fork']==FORK and meta['upstream']==UPSTREAM and meta.get('clear')==PROOF and
            meta['scenario']=='paired' and not meta['profile'] and meta['exit']==0,'failed clear proof')
    template=(ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes()==settings(preset(template,True,meta['vr']),meta),'changed proof ini')
    log=(run/'stdout.log').read_text(errors='replace')
    render_thread(log,'RenderThread=1')
    require(' quit\n' in (run/'bin/Harness.log').read_text() and 'RT watchdog:' not in log,'incomplete clear proof')
    for row in replays(log,plan.EYE if meta['vr'] else plan.DESKTOP):
        yield (run.name,*row)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--proof',action='store_true')
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    launches,shared,data=[],{},[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        meta=json.loads((run/'meta.json').read_text())
        require(meta['binary']==plan.digest(run/'bin/Oblivion'),'binary drift')
        for key in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner'):
            require(shared.setdefault(key,meta[key])==meta[key],key+' drift')
        launches.append((meta['started'],meta['finished']))
        require(meta['assets']==plan.digest(ROOT/'assets.json'),'changed assets')
        data.extend(proof(run,meta) if args.proof else rows(run,meta))
    launches.sort()
    require(all(a<b for a,b in launches) and all(a[1]<b[0] for a,b in zip(launches,launches[1:])),'overlap')
    out=csv.writer(sys.stdout,lineterminator='\n')
    if args.proof:
        out.writerow('run,slot,late,width,height,bytes,zbytes,colour,depth'.split(','))
        out.writerows(data)
        return
    out.writerow(('run,mode,phase,window,group,metric,folded,blocks,mean_a,max_a,mean_b,max_b,delta,median,'
                  'faster').split(','))
    out.writerows(data)


if __name__=='__main__':
    main()
