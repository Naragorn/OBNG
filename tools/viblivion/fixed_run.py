#!/usr/bin/env python3
"""Replay both recorded distributions with both cameras, using private runs only."""
import argparse
import re

from bench_frames import require
import bench_plan as plan
from merge_xr import ROOT
from paired_run import classic, native_run
from survey_report import capture, frames
from survey_records import HEADER, META, STRIDE


def projection(draw, lens):
    return draw.vs[:144]+lens.vs[144:208]+draw.vs[208:]


def record(draw, lens, i, variant, w, h):
    meta = META.pack(0,0,draw.vb,draw.ib,w,h,draw.n,draw.start,draw.count,52,4,405,
                     *draw.state,*draw.textures,0,0,0,0,0,i,variant,0)
    return meta+projection(draw,lens)+draw.ps


def serialize(a,b,vr,*,cases=None):
    expected = ('left','right') if vr else ('mono',)
    require(tuple(a) == tuple(b) == expected, 'wrong packet views')
    w,h = plan.EYE if vr else plan.DESKTOP
    rows = []
    if cases is None:
        cases = ((a,a),(a,b),(b,a),(b,b))
    require(len(cases)==4, 'four control cases required')
    for case,(src,lens) in enumerate(cases,1):
        require(tuple(src)==tuple(lens)==expected and all(src.values()) and all(lens.values()), 'empty control')
        for eye in expected:
            for d in src[eye]:
                require(d.ready and d.blend and not d.state[13], 'unsafe material')
                rows.append(record(d,lens[eye][0],len(rows)+1,case,w,h))
    require(0 < len(rows) <= 384, 'unsupported packet size')
    header = HEADER.pack(b'OBFIX002',STRIDE,384,len(rows),0,0,0,0,0,0,0,0,w,h)
    return header+b''.join(rows)


def sources(c,n):
    classic_meta, classic_bounds, classic_rows = capture(c)
    native_meta, native_bounds, native_rows = capture(n)
    require(classic_meta.get('grass_format') == native_meta.get('grass_format') == 2, 'missing material fingerprints')
    vr = native_meta['vr']
    require(classic_meta['engine'] == 'classic' and native_meta['engine'] == 'native' and
            classic_meta['vr'] == vr and native_meta['assets'] == classic_meta['assets'], 'inputs differ')
    a = list(frames(classic_meta,classic_bounds,classic_rows))
    b = list(frames(native_meta,native_bounds,native_rows))
    require(len(a)>=3 and len(b)>=3,'missing settled observations')
    return vr, a[0][1], b[0][1]


def packet(c,n):
    vr, a, b = sources(c,n)
    return vr, serialize(a,b,vr)


def launch(vr,data,specs,*,placement=False):
    for spec in specs:
        m=re.fullmatch(r'([A-Za-z0-9_-]+):(classic|native)',spec)
        require(m,'expected NAME:classic or NAME:native')
        run=ROOT/'runs'/m[1]
        require(run.resolve()==run and not run.exists(),'new private folder required')
        print('Launching frozen replay',spec,flush=True)
        require(not placement or m[2]=='native','native placement only')
        if m[2]=='classic':
            classic(run,vr,True,fixed=data)
        else:
            native_run(run.name,vr,'placement-control' if placement else 'grass-survey',fixed=data)
        print('Finished frozen replay',spec,flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exclusive',action='store_true',required=True)
    parser.add_argument('classic_source')
    parser.add_argument('native_source')
    parser.add_argument('specs', nargs='+')
    args=parser.parse_args()
    vr, data = packet(args.classic_source,args.native_source)
    launch(vr,data,args.specs)


if __name__ == '__main__':
    main()
