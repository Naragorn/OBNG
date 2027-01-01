#!/usr/bin/env python3
"""Attribute post and other time to draw intervals and the remaining work."""
import argparse
from collections import Counter, defaultdict
import csv
import json
from math import isfinite
import struct
import sys

import bench_frames as metrics
from bench_frames import require
import bench_plan as plan
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report

ROW=struct.Struct('<QdQ18I')
CATEGORIES={3:'post',4:'other'}


def intervals(stream):
    header=stream.read(ROW.size)
    require(len(header)==ROW.size,'missing post trace header')
    count,*reserved=ROW.unpack(header)
    require(0<count<1<<20 and not any(reserved),'invalid post header')
    while count:
        n=min(count,4096)
        chunk=stream.read(n*ROW.size)
        require(len(chunk)==n*ROW.size,'short post trace')
        for frame,ms,shader,category,verts,flags,w,h,fmt,*inputs in ROW.iter_unpack(chunk):
            require(frame and isfinite(ms) and ms>=0 and category in CATEGORIES,'invalid post interval')
            if verts:
                require(w and h and flags<32,'invalid draw')
            else:
                require(not any((shader,flags,w,h,fmt,*inputs)),'residual carries draw state')
            yield frame,ms,(category,shader,verts,flags,w,h,fmt),tuple(inputs)
        count-=n


def summarize(records,frames,gpu):
    require(frames and len(set(frames))==len(frames) and set(frames)<=gpu.keys(),'bad frame IDs')
    totals={i:Counter() for i in frames}
    calls=Counter()
    state=defaultdict(Counter)
    for frame,ms,key,inputs in records:
        if frame in totals:
            totals[frame][key]+=ms
            calls[key]+=1
            state[key][inputs]+=1
    for cat,name in CATEGORIES.items():
        keys=sorted(k for k in calls if k[0]==cat)
        for i in frames:
            expected=float(gpu[i]['gpu_'+name])
            require(expected>=0 and abs(sum(totals[i][k] for k in keys)-expected)<=.00051,
                    f'{name} mismatch at frame {i}')
        require(cat!=3 or any(k[2] for k in keys),'no timed post draws')
        for k in keys:
            times=[totals[i][k] for i in frames]
            view=state[k].most_common(1)[0][0]
            bindings=' '.join('x'.join(map(str,view[i:i+3])) for i in range(0,12,3))
            yield (name,f'{k[1]:016x}' if k[2] else 'residual',*k[2:],len(frames),
                   sum(k in totals[i] for i in frames),calls[k],f'{sum(times)/len(times):.6f}',
                   f'{max(times):.6f}',len(state[k]),bindings)


def rows(run):
    meta=json.loads((run/'meta.json').read_text())
    folder=run/'bin'
    require(meta['binary']==plan.digest(folder/'Oblivion'),'changed binary')
    result=report(run,post_trace=True)
    start,_=native_script((folder/'Harness.log').read_text(errors='replace'))
    _,presents,gpu=metrics.read_profiles(folder)
    for name,(a,b) in WINDOWS.items():
        ids=[r[1] for r in metrics.window(presents,start+a*NS,start+b*NS)[1:]]
        with (folder/'post.bin').open('rb') as stream:
            for stats in summarize(intervals(stream),ids,gpu):
                yield (run.name,'xr' if result['vr'] else 'desktop',name,*stats)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    launches,shared,data=[],{},[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        meta=json.loads((run/'meta.json').read_text())
        for key in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner'):
            require(shared.setdefault(key,meta[key])==meta[key],key+' drift')
        launches.append((meta['started'],meta['finished']))
        data.extend(rows(run))
    launches.sort()
    require(all(a<b for a,b in launches) and all(a[1]<b[0] for a,b in zip(launches,launches[1:])),'overlap')
    out=csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(('run,mode,window,category,shader,verts,flags,width,height,format,frames,active,calls,'
                  'mean_ms,worst_ms,bindings,common_inputs').split(','))
    out.writerows(data)


if __name__=='__main__':
    main()
