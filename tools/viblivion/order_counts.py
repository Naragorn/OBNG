#!/usr/bin/env python3
"""Measure invocations under matched ordering. Never score the query runs as GPU timing."""
import argparse
from collections import Counter
import csv
import json
import sys

from bench_frames import read_profiles,require,window
from fragment_report import records
import depth_counts
from merge_xr import ROOT
from opaque_report import decode
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import report,NS
from shader_pair_report import blocks,details


def calls(rows,work):
    totals,primitives,draws=Counter(),Counter(),Counter()
    for frame,n,calls,tag,state,sample,mode in rows:
        require(frame>0 and not sample and not mode and tag in (14,405),'unexpected replay in counter run')
        if tag==14:
            continue
        require(state&7==7 and n>0,'wrong grass state')
        draws[frame]+=1
        totals[frame]+=calls
        primitives[frame]+=n
    for i,n in draws.items():
        require(i in work and work[i][2]==n and work[i][1]==3*primitives[i],'worker and GPU counts differ')
    return totals


def analyze(run,meta,depth=False):
    require(meta['opaque']==('depth-near-count' if depth else 'order-count'),'wrong counter build or timing run')
    report(run,shader_pairs=True,fragments=True)
    phase=meta['shader_pairs']
    folder=run/'bin'
    start,_=native_script((folder/'Harness.log').read_text(errors='replace'))
    work=decode((folder/'opaque.bin').read_bytes(),phase)
    _,presents,gpu=read_profiles(folder)
    with (folder/'fragments.bin').open('rb') as stream:
        samples=(depth_counts.calls(records(stream),work,phase) if depth else {'all':calls(records(stream),work)})
    for name,(a,b) in WINDOWS.items():
        ids=[r[1] for r in window(presents,start+a*NS,start+b*NS)[1:]]
        require(all(i in samples['all'] for i in ids),'missing grass frame')
        groups=blocks(ids)
        bad=('readbacks','ring_overflows','pipelines_created','shaders_compiled')
        matched=[g for g in groups if len({work[i] for i in g})==1 and
                 not any(int(gpu[i][k]) for i in g for k in bad)]
        if name=='road':
            require(matched and any(work[g[0]][5] for g in matched),'no active road work')
        for key,counts in samples.items():
            prefix=[run.name,name,phase]+([key] if depth else [])
            yield [*prefix,len(groups),*details(matched,phase,counts)]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--depth',action='store_true',help='split depth, colour and unmodified grass invocations')
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    shared,launches,rows={},[],[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        meta=json.loads((run/'meta.json').read_text())
        for field in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner'):
            require(shared.setdefault(field,meta[field])==meta[field],field+' drift')
        launches.append((meta['started'],meta['finished']))
        rows.extend(analyze(run,meta,args.depth))
    launches.sort()
    require(all(a<b for a,b in launches) and all(a[1]<b[0] for a,b in zip(launches,launches[1:])),'overlap')
    out=csv.writer(sys.stdout,lineterminator='\n')
    labels='run,scene,phase,'+('metric,' if args.depth else '')
    out.writerow((labels+'all,matched,mean_a,max_a,mean_b,max_b,delta,median,lower').split(','))
    out.writerows(rows)


if __name__=='__main__':
    main()
