#!/usr/bin/env python3
"""Read OBNG timestamps only in complete summary windows of the paired scene."""
import argparse
import csv
import json
import re
import sys

from bench_frames import require
import bench_plan as plan
from merge_xr import ROOT
from paired_checks import classic_script
from paired_report import report

sys.path.insert(0,str(plan.PROJECT/'tools/re'))
import gpu_passes


def validate_targets(lines,lo,hi,size):
    # GpuPassTimer retains the last nonzero target per finish. Finish 0
    # can be a shadow texture. Validate the entire list in each window.
    previous = tick = None
    seen = 0
    target = re.compile(r'#(\d+) [\d.]+ \([^;]*?target (\d+x\d+)\)')
    for line in lines:
        if m := gpu_passes.TICK.search(line):
            previous,tick = tick,int(m[1])
            continue
        if previous is None or not lo<=previous<tick<=hi:
            continue
        if not gpu_passes.COUNTS.match(line.partition(gpu_passes.PREFIX)[2]):
            continue
        targets = target.findall(line)
        require(len(targets)==line.count('target ') and [int(i) for i,_ in targets]==list(range(len(targets))),
                'unrecognized finish')
        sizes = [s for _,s in targets]
        allowed = {size,'1024x1024'}
        if size == '1280x800':
            allowed.add('256x256')
        require(sizes.count(size)==1 and set(sizes)<=allowed,'unexpected targets')
        seen += 1
    return seen


def checked(totals):
    require(totals.ready > 0 and not (totals.lost or totals.dropped or totals.disjoint),
            'missing or unreliable timestamps')
    return totals


def summaries(lines, lo, hi, size):
    # Both clocks are Proton QPC converted to ns in the paired runner.
    # Group by actual summary ticks. Do not extrapolate partial windows.
    lo, hi = lo//100, hi//100
    ticks = [int(m[1]) for line in lines if (m := gpu_passes.TICK.search(line))]
    pairs = [(a,b) for a,b in zip(ticks,ticks[1:]) if lo <= a < b <= hi]
    require(len(pairs) >= 2, 'not enough complete summaries')
    require(validate_targets(lines,lo,hi,size)==len(pairs), 'missing target records')
    total = checked(gpu_passes.read_lists(lines,lo,hi))
    parts = [checked(gpu_passes.read_lists(lines,a,b)) for a,b in pairs]
    require(total.windows == len(parts) and total.ready == sum(w.ready for w in parts), 'clock drift')
    return total, parts, (pairs[-1][1]-pairs[0][0])/10**7


def costs(total, parts):
    for name in ('elapsed','image','shadows'):
        yield (name,'',total.windows,getattr(total,name)/total.ready,
               max(getattr(w,name)/w.ready for w in parts),'')
    for key, value in total.times.most_common():
        # Missing from a top list does not mean zero time. Show how
        # often each label occurred and keep partial totals explicit.
        active = [w for w in parts if key in w.times]
        yield (*key,len(active),value/total.ready,max(w.times[key]/w.ready for w in active),
               round(total.records[key]/total.ready,3))


def observe(name):
    run = ROOT/'runs'/name
    require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','unexpected path')
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine']=='classic' and meta.get('pass_profile') and report(run)['profile'],
            'paired Classic GPU run required')
    slot, = run.glob('scenario/*-slot*')
    bounds,_ = classic_script((slot/'OBVR.log').read_text(errors='replace'))
    lines = gpu_passes.plugin_log(slot).read_text(errors='replace').splitlines()
    size = '%dx%d' % (plan.EYE if meta['vr'] else plan.DESKTOP)
    for window,(lo,hi) in bounds.items():
        total,parts,seconds = summaries(lines,lo,hi,size)
        for tag,shader,visible,mean,worst,records in costs(total,parts):
            yield (name,window,tag,shader,total.ready,f'{seconds:.5f}',len(parts),visible,
                   f'{mean:.5f}',f'{worst:.5f}',records)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names',nargs='+')
    names = parser.parse_args().names
    require(len(set(names))==len(names),'duplicate run')
    results = [r for name in names for r in observe(name)]
    out = csv.writer(sys.stdout,lineterminator='\n')
    out.writerow('run window tag shader samples seconds windows visible mean_ms max_window_mean_ms records'.split())
    out.writerows(results)
