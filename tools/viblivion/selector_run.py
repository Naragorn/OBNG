#!/usr/bin/env python3
"""Isolate the third grass placement and its adjacent selector, with no writes."""
from dataclasses import replace
import argparse
import csv
import sys

from bench_frames import require
from fixed_run import launch, serialize, sources
from fixed_report import measured, validate_sources


def includes_third(d):
    return d.start <= 6*d.step < d.start+3*d.count


def isolate(d, slot):
    require(slot in (2,3) and includes_third(d), 'missing third placement')
    # Both single-group controls get the exact same original placement.
    # Preserve c22 even in the c23 test, including any direct reads of it.
    start = (20+slot)*16
    vs = d.vs[:start]+d.vs[22*16:23*16]+d.vs[start+16:]
    return replace(d,vs=vs,start=slot*3*d.step,count=d.step)


def selected(group,slot):
    result = {eye:[isolate(d,slot) for d in draws if includes_third(d)] for eye,draws in group.items()}
    require(all(result.values()),'no selector control for a view')
    return result


def selection(vr, a, b):
    cases = []
    for group in (a,b):
        for slot in (2,3):
            part = selected(group,slot)
            cases.append((part,part))
    return serialize(a,b,vr,cases=cases)


def counts(results,engine,case):
    return [results[engine][k][0][0] for k in sorted(results[engine]) if k[0]==case]


def compare(name,source,full,probe,base,first):
    original = [(eye,d) for eye,g in source.items() for d in g]
    a,b = (counts(full,e,base) for e in ('classic','native'))
    check = [(i,q,r) for i,(q,r) in enumerate(zip(a,b,strict=True)) if includes_third(original[i][1])]
    c2,n2,c3,n3 = (counts(probe,e,case) for case in (first,first+1) for e in ('classic','native'))
    require(len(original)==len(a) and len(check)==len(c2)>0,'incomplete control set')
    for (i,c,n),p,q,r,s in zip(check,c2,n2,c3,n3,strict=True):
        eye,d = original[i]
        require(p[0]<=c[0] and q[0]<=n[0], 'isolated group exceeds full draw')
        yield [name,eye,i+1,d.n,c[0]-n[0],p[0],q[0],r[0],s[0],p[1],q[1],r[1],s[1],
               (c[0]-p[0])-(n[0]-q[0])]


def report(c,n,fc,fn,sc,sn):
    vr,a,b=sources(c,n)
    data=serialize(a,b,vr)
    full=measured(vr,data,fc,fn)
    validate_sources(data,dict(classic=a,native=b),full)
    probe=measured(vr,selection(vr,a,b),sc,sn)
    yield from compare(c,a,full,probe,1,1)
    yield from compare(n,b,full,probe,4,3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--exclusive',action='store_true')
    mode.add_argument('--report',action='store_true')
    parser.add_argument('args',nargs='+')
    args=parser.parse_args()
    if args.exclusive:
        c,n,*runs=args.args
        vr,a,b=sources(c,n)
        require(runs,'missing run')
        launch(vr,selection(vr,a,b),runs)
        return
    results=[row for spec in args.args for row in report(*spec.split(','))]
    out=csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(('source eye draw vertices raw_gap c2 n2 c3 n3 alpha_c2 alpha_n2 alpha_c3 alpha_n3 '
                  'raw_residual').split())
    out.writerows(results)


if __name__ == '__main__':
    main()
