#!/usr/bin/env python3
"""Verify the third placement against the unchanged fourth position and full draws."""
import argparse
from collections import Counter
import csv
import json
import sys

from bench_frames import require
from fixed_report import measured, validate_sources, ROOT
from fixed_run import launch, serialize, sources
from selector_run import counts, includes_third, selection


def corrected_delta(before, after, baseline, fixed):
    old2,old3=baseline
    new2,new3=fixed
    require(old2==(0,0),'reference no longer reproduces the problem')
    require(new2==new3==old3,'placement or neighbor differs')
    require(tuple(a-b for a,b in zip(after,before,strict=True))==old3,'unexpected change in full draw')


def check(source, views, full, selected, new_full, new_selected, case, slot):
    orig = [(eye,d) for eye,g in views.items() for d in g]
    a,b,c = (counts(data,engine,case) for data,engine in
             ((full,'classic'),(full,'native'),(new_full,'native')))
    pairs = [list(zip(counts(q,'native',slot),counts(q,'native',slot+1),strict=True))
             for q in (selected,new_selected)]
    expected = list(zip(counts(selected,'classic',slot),counts(selected,'classic',slot+1),strict=True))
    stats, seen = Counter(),0
    for (eye,d),control,before,after in zip(orig,a,b,c,strict=True):
        stats['draws']+=1
        stats['raw_gap_before']+=abs(control[0]-before[0])
        stats['raw_gap_after']+=abs(control[0]-after[0])
        if not includes_third(d):
            require(before==after,'unaffected group changed')
            continue
        require(expected[seen][0]==expected[seen][1],'Classic neighbor control failed')
        corrected_delta(before,after,pairs[0][seen],pairs[1][seen])
        seen+=1
        stats['raw_nonzero']+=int(after[0]>before[0])
        stats['alpha_nonzero']+=int(after[1]>before[1])
        stats['raw_added']+=after[0]-before[0]
        stats['alpha_added']+=after[1]-before[1]
    require(len(pairs[0])==len(pairs[1])==len(expected)==seen and stats['alpha_nonzero'],'missing comparisons')
    return [source,stats['draws'],seen,stats['raw_nonzero'],stats['alpha_nonzero'],stats['raw_added'],
            stats['alpha_added'],stats['raw_gap_before'],stats['raw_gap_after']]


def compare(c,n,fc,fn,sc,sn,fix,probe):
    vr,a,b=sources(c,n)
    data,control=serialize(a,b,vr),selection(vr,a,b)
    full=measured(vr,data,fc,fn)
    validate_sources(data,dict(classic=a,native=b),full)
    selected=measured(vr,control,sc,sn)
    new_full=measured(vr,data,fc,fix)
    new_selected=measured(vr,control,sc,probe)
    def metadata(run):
        return json.loads((ROOT/'runs'/run/'meta.json').read_text())
    for arm,enabled in (((fn,sn),False),((fix,probe),True)):
        meta=list(map(metadata,arm))
        require(all(m.get('placement',False)==enabled for m in meta) and meta[0]['binary']==meta[1]['binary'],
                'placement binary or switch mismatch')
    yield check(c,a,full,selected,new_full,new_selected,1,1)
    yield check(n,b,full,selected,new_full,new_selected,4,3)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--exclusive',action='store_true')
    mode.add_argument('--report',action='store_true')
    parser.add_argument('args',nargs='+')
    args=parser.parse_args()
    if args.exclusive:
        c,n,probe,fix=args.args
        vr,a,b=sources(c,n)
        for name,data in ((probe,selection(vr,a,b)),(fix,serialize(a,b,vr))):
            launch(vr,data,[name+':native'],placement=True)
        return
    results=[row for spec in args.args for row in compare(*spec.split(','))]
    out=csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(('source draws checked raw_nonzero alpha_nonzero raw_added alpha_added '
                  'raw_abs_gap_before raw_abs_gap_after').split())
    out.writerows(results)


if __name__ == '__main__':
    main()
