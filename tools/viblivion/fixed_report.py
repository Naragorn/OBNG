#!/usr/bin/env python3
"""Compare frozen indexed commands using the two API implementations."""
import argparse
import csv
from itertools import groupby
import sys

from bench_frames import require
from fixed_run import sources, serialize
from merge_xr import ROOT
from survey_report import capture
from survey_records import HEADER, META, STRIDE


def commands(data):
    h = HEADER.unpack_from(data)
    require(h[0]==b'OBFIX002' and h[1]==STRIDE and 0<h[3]<=384 and len(data)==64+h[3]*STRIDE, 'bad packet')
    items = {}
    groups = {0:set(),1:set()}
    for i in range(1,h[3]+1):
        block=data[64+(i-1)*STRIDE:64+i*STRIDE]
        fields=META.unpack_from(block)
        require(fields[65]==i and 1<=fields[66]<=4,'invalid packet index')
        items[i]=(fields,block[288:])
        groups[(fields[66]-1)//2].add(i)
    require(all(groups.values()),'missing distribution')
    return items,groups


def check_draw(draw,source):
    fields,values=source
    require((draw.vb,draw.ib)==fields[2:4] and (draw.n,draw.start,draw.count)==fields[6:9] and
            draw.state == fields[12:28] and draw.vs+draw.ps == values and draw.ready, 'frozen data drift')
    require(draw.textures[24:26] == fields[52:54] and draw.textures[:3] == fields[28:31] and draw.textures[4:8] == fields[32:36], 'diffuse sampler drift')
    return fields[66]


def rollup(name,inputs,meta,bounds,rows):
    items,groups=commands(inputs)
    lo,hi=bounds['road']
    results={}
    for frame,g in groupby(rows,lambda r:r.frame):
        batch=list(g)
        if not lo<=batch[0].stamp<hi:
            continue
        required=set(d.replay for d in batch)
        require(len(required)==len(batch) and required in groups.values(), 'incomplete or duplicated packet')
        for d in batch:
            case=check_draw(d,items[d.replay])
            key=(case,d.replay)
            results.setdefault(key,[]).append((d.samples[:2],d.textures[3]))
    require({k[1] for k in results} == set(items), 'missing packet draws')
    for key,group in results.items():
        require(len(group)>=2 and len(set(group))==1, f'{name} unstable or missing repeats in {key}')
    return results


def validate_sources(data, sources, results):
    """Refuse cross-engine interpretation if an original failed to reproduce itself."""
    items, _ = commands(data)
    for engine, case in (('classic', 1), ('native', 4)):
        keys = sorted(k for k in results[engine] if k[0] == case)
        original = [d for eye in sources[engine].values() for d in eye]
        require(len(keys) == len(original), f'{engine} missing reference draws')
        for d, key in zip(original, keys, strict=True):
            check_draw(d, items[key[1]])
            samples, levels = results[engine][key][0]
            require(samples == d.samples[:2] and levels == d.textures[3],
                    f'{engine} failed to reproduce its own draw {key[1]}')


def measured(vr,inputs,c,n):
    results,spans={},[]
    for name in (c,n):
        meta,bounds,rows=capture(name,True)
        engine=meta['engine']
        require(vr == meta['vr'] and engine not in results,'mode or renderer mismatch')
        folder=ROOT/'runs'/name
        file=folder/'OBNGFixed.bin' if engine=='classic' else folder/'bin/OBNGFixed.bin'
        require(file.read_bytes()==inputs,'unexpected input commands')
        spans.append((meta['started'],meta['finished']))
        results[engine]=rollup(name,inputs,meta,bounds,rows)
    spans.sort()
    require(spans[0][0]<spans[0][1]<spans[1][0]<spans[1][1],'overlapping replays')
    require(results['classic'].keys()==results['native'].keys(),'unmatched draws')
    return results


def paired(a,b,c,n):
    vr,classic_source,native_source=sources(a,b)
    inputs=serialize(classic_source,native_source,vr)
    results=measured(vr,inputs,c,n)
    items,_=commands(inputs)
    validate_sources(inputs,dict(classic=classic_source,native=native_source),results)
    for case in range(1,5):
        keys = sorted(k for k in results['classic'] if k[0]==case)
        views = [list(g) for _,g in groupby(keys,lambda k:items[k[1]][1][144:208])]
        require(len(views)==(2 if vr else 1),'incomplete views')
        for k in keys:
            eye = ('left' if k in views[0] else 'right') if vr else 'mono'
            x,y = (results[e][k] for e in ('classic','native'))
            (u,v),m = x[0]
            (p,q),t = y[0]
            yield [a,b,c,n,case,eye,k[1],len(x),len(y),m,t,u,p,p-u,v,q,q-v]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('groups',nargs='+',help='CLASSIC_SOURCE,NATIVE_SOURCE,CLASSIC_REPLAY,NATIVE_REPLAY')
    args=parser.parse_args()
    rows=[]
    for group in args.groups:
        rows.extend(paired(*group.split(',')))
    out=csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(('classic_source native_source classic_run native_run case eye index runs_c runs_n mips_c mips_n '
                  'raw_c raw_n delta_raw alpha_c alpha_n delta_alpha').split())
    out.writerows(rows)


if __name__ == '__main__':
    main()
