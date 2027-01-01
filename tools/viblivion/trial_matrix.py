#!/usr/bin/env python3
"""Check an eight-launch comparison against the same saved pre-survey executable."""
import argparse
import gradient_checks as gradients
import clear_checks as clears
import json
import sys

from alpha_report import conditions
from bench_frames import require
from merge_xr import ROOT
from paired_report import report, export


def unique(seen, key, value, reason):
    require(seen.setdefault(key,value)==value, reason)


def check(entries,mode):
    shared, arms = {}, set()
    times=[]
    require(mode in ('opaque','mask','placement','order',*gradients.LIVE,clears.TRIAL), 'unreviewed timing arm')
    options={'RenderThread=1':'off','RenderThread=1+presurvey':'previous',
             'RenderThread=1+'+mode:'candidate','OBNG':'classic'}
    for meta,result in entries:
        require(not meta.get('profile') and not meta.get('pass_profile') and not meta.get('validation') and
                result['options'] in options, 'profiled, diagnostic or mixed timing arm')
        vr=meta['vr']
        arm=options[result['options']]
        require((vr,arm) not in arms,'duplicate comparison arm')
        arms.add((vr,arm))
        unique(shared,'assets',meta['assets'],'asset drift')
        times.append((meta['started'],meta['finished']))
        if arm=='classic':
            require(meta['engine']=='classic','missing Classic')
            continue
        require(meta['engine']=='native', 'missing renderer')
        for field in ('kernel','cpu','files','runtime','shaders','glyphs','plan','paired_plan','runner'):
            unique(shared,field,meta[field],field+' drift')
        unique(shared,vr,result['positions'],'native scene anchors differ')
        unique(shared,'previous' if arm=='previous' else 'trial',meta['binary'],'binary drift')
    require(arms=={(vr,arm) for vr in (True,False) for arm in options.values()},'missing control or trial')
    require(shared['previous']!=shared['trial'],'identical binaries')
    times.sort()
    require(all(a<b for a,b in times) and all(a[1]<b[0] for a,b in zip(times,times[1:])),'overlapping launches')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('opaque','mask','placement','order',*gradients.LIVE,clears.TRIAL))
    parser.add_argument('--conditions', action='store_true')
    parser.add_argument('names',nargs=8)
    args=parser.parse_args()
    entries=[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        entries.append((json.loads((run/'meta.json').read_text()),report(run)))
    check(entries,args.mode)
    (conditions if args.conditions else export)([r for _,r in entries],sys.stdout)


if __name__=='__main__':
    main()
