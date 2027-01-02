"""Read active CPU time and wall time of complete pairs of world submissions."""
import argparse
from itertools import pairwise
from math import prod

from bench_frames import CAPACITY, ROW, describe, require
from bench_plan import EYE
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import NS, report

ORDER = [(eye,stage) for eye in (0,1) for stage in range(6)]
BANDS = ('setup','water','offscreen','scene','post')


def decode(data):
    require(len(data)==CAPACITY*ROW.size,'truncated eye clock')
    t,n,left,right = ROW.unpack_from(data)
    require(0<n<CAPACITY and n%12==0 and not (t or left or right),'incomplete stereo trace')
    rows = list(ROW.iter_unpack(memoryview(data)[ROW.size:(n+1)*ROW.size]))
    require(all(a[0]<b[0] for a,b in pairwise(rows)),'wall clock reversal')
    pairs = [rows[i:i+12] for i in range(0,n,12)]
    for group in pairs:
        require([row[2:] for row in group]==ORDER,'wrong eye or missing phase')
        for a,b in pairwise(group):
            require(0<=a[1]<=b[1] and b[1]-a[1]<=b[0]-a[0]+100_000,'invalid thread time')
    return pairs


def summarize(pairs,start,end,expected):
    require(pairs[0][0][0]<start<end<pairs[-1][-1][0],'missing clock coverage')
    groups = [p for p in pairs if start<=p[0][0] and p[-1][0]<=end]
    require(groups and expected and abs(len(groups)-expected)<=3,'unmatched submission count')
    for stage,name in [*enumerate(BANDS),(None,'world')]:
        first,last = (0,5) if stage is None else (stage,stage+1)
        for eye,offsets in [('left',[0]),('right',[6]),('both',[0,6])]:
            stats = []
            for clock in (1,0):
                values = [sum(p[j+last][clock]-p[j+first][clock] for j in offsets)/1e6 for p in groups]
                desc = describe(values)
                stats.extend(round(desc[key],5) for key in ('mean','worst'))
            yield name,eye,len(groups),*stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    args = parser.parse_args()
    run = ROOT/'runs'/args.run
    require(run.parent==ROOT/'runs' and run.resolve()==run and run.name==args.run,'invalid run')
    results = report(run)
    require(results['options']=='RenderThread=1+eye-work','standalone stereo profile required')
    log = (run/'bin/Harness.log').read_text(errors='replace')
    epoch,_ = native_script(log)
    pairs = decode((run/'bin/eye-work.bin').read_bytes())
    print('stop,phase,eye,pairs,cpu_mean_ms,cpu_max_ms,wall_mean_ms,wall_max_ms')
    for stop,(a,b) in WINDOWS.items():
        scene = results['scenes'][stop]
        for row in summarize(pairs,epoch+a*NS,epoch+b*NS,scene['stereo']['n']):
            print(stop,*row,sep=',')
        for label in ('gpu_ms','gpu_scene','gpu_post','gpu_water'):
            gpu = scene['vk'][label]
            print(stop,label,'ns_per_output_pixel',round(gpu['mean']*1e6/(2*prod(EYE)),5),sep=',')


if __name__=='__main__':
    main()
