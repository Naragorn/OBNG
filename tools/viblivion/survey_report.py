#!/usr/bin/env python3
"""Measure projected area and eye inputs without treating control replays as timings."""
import argparse
from collections import Counter
import csv
from itertools import groupby
import json
from math import atan, degrees, isfinite, sqrt
import sys

from bench_frames import require
import bench_plan as plan
from paired_checks import classic_script, native_script
from paired_plan import WINDOWS
from paired_report import report, ROOT, NS
from survey_records import read_trace


def dot(a,b):
    return sum(a[i]*b[i] for i in range(3))


def cross(a,b):
    return tuple(a[(i+1)%3]*b[(i+2)%3]-a[(i+2)%3]*b[(i+1)%3] for i in range(3))


def camera(row):
    x,y,z,w = (row.vector(i) for i in range(9,13))
    require(all(map(isfinite,x+y+z+w)) and abs(dot(w,w)-1) < .001, 'invalid perspective')
    a,b,c = cross(y,w),cross(w,x),cross(x,y)
    det = dot(x,a)
    require(abs(det) > .01, 'degenerate perspective')
    eye = tuple(-(x[3]*a[i]+y[3]*b[i]+w[3]*c[i])/det for i in range(3))
    def tangents(axis):
        k = dot(axis,w)/dot(w,w)
        scale = sqrt(dot(axis,axis)/dot(w,w)-k*k)
        return (-1-k)/scale,(1-k)/scale
    left,right = tangents(x)
    bottom,top = tangents(y)
    near = -(dot(eye,z)+z[3])*dot(w,w)/dot(z,w)
    return (*eye,left,right,bottom,top,near)


def capture(name,frozen=False):
    folder = ROOT/'runs'/name
    require(folder.resolve()==folder and folder.name==name and folder.parent==ROOT/'runs','invalid run')
    meta = json.loads((folder/'meta.json').read_text())
    require(meta.get('grass_survey') and not meta.get('profile') and bool(meta.get('grass_fixed'))==frozen,
            'private survey required')
    result = report(folder,survey=True)
    vr = meta['vr']
    if meta['engine']=='classic':
        slot, = folder.glob('scenario/*-slot*')
        bounds,_ = classic_script((slot/'OBVR.log').read_text(errors='replace'))
        path = slot/'plugin-logs/OBNGGrass.log'
        arm = 1
        require(result['options']=='OBNG','different classic controls')
    else:
        t,_ = native_script((folder/'bin/Harness.log').read_text())
        bounds = {k:(t+a*NS,t+b*NS) for k,(a,b) in WINDOWS.items()}
        path = folder/'bin/OBNGGrass.log'
        arm = 2
        expected = 'RenderThread=1+placement' if frozen and meta.get('placement') else 'RenderThread=1'
        require(result['options']==expected,'different native controls')
    rows=read_trace(path,arm,plan.EYE if vr else plan.DESKTOP,frozen,meta.get('grass_format',1))
    return meta, bounds, rows


def views(group,vr):
    batches = [list(g) for k,g in groupby(group,lambda r:r.vs[144:208])]
    require(len(batches) == (2 if vr else 1),'unexpected per-eye pass split')
    if vr:
        a,b = (camera(g[0]) for g in batches)
        require(3 < b[0]-a[0] < 6 and abs(a[1]-b[1]) < .2 and abs(a[2]-b[2]) < .2,
                'wrong eye order or separation')
    return dict(zip(('left','right') if vr else ('mono',),batches,strict=True))


def frames(meta,bounds,rows,scene='road'):
    lo,hi = bounds[scene]
    for frame,g in groupby(rows,lambda r:r.frame):
        group = list(g)
        if lo <= group[0].stamp < hi:
            require(all(r.ready for r in group), 'unfinished sample in window')
            require(all(r.blend and r.state[:6]==(1,1,4,1,5,10) for r in group),'unexpected grass state')
            yield frame, views(group,meta['vr'])


def placements(group):
    parts=Counter()
    for row in group:
        data=row.instances()
        for i in range(0,len(data),16):
            parts[row.vb,data[i:i+16]]+=1
    return parts


def samples(name,meta,bounds,rows):
    n = 0
    for frame,batches in frames(meta,bounds,rows):
        n += 1
        overlap = ''
        if meta['vr']:
            a,b = [placements(g) for g in batches.values()]
            overlap = sum((a&b).values())
        for eye,group in batches.items():
            pos = camera(group[0])
            fov = degrees(atan(pos[4])-atan(pos[3]))
            values = [sum(x) for x in zip(*(r.samples+(r.live,) for r in group))]
            yield [name,meta['engine'],eye,frame,group[0].stamp,len(group),
                   sum(r.count for r in group),sum(r.groups for r in group),overlap,*values,
                   *(f'{x:.6f}' for x in (*pos,fov))]
    require(n>=3,'too few complete frames')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    times, result = [], []
    for name in args.names:
        meta, bounds, rows = capture(name)
        times.append((meta['started'],meta['finished']))
        result.extend(samples(name,meta,bounds,rows))
    times.sort()
    require(all(a<b for a,b in times) and all(a[1]<b[0] for a,b in zip(times,times[1:])),'overlapping runs')
    w = csv.writer(sys.stdout,lineterminator='\n')
    w.writerow(('run engine eye frame ns draws triangles groups shared_groups raw alpha depth both live '
                'x y z left right bottom top near hfov').split())
    w.writerows(result)


if __name__ == '__main__':
    main()
