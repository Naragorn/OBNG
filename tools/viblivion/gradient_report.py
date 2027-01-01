#!/usr/bin/env python3
"""Verify the exact shader pair and report output differences before refusing a failed trial."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import struct

from bench_frames import require
import bench_plan as plan
from gradient_checks import PROOFS,settings
from merge_xr import FORK,ROOT,UPSTREAM
from paired_checks import render_thread
from paired_plan import preset
from replay_report import read_replays
from shader_delta_report import cache,module
from shader_modes import disassembled


def keys(text):
    rows=re.findall(r'^([0123]) ([0-9a-f]{32})$',text,re.M)
    require(len(rows)==len(text.splitlines()) in (3,4) and [int(i) for i,_ in rows]==list(range(len(rows))) and
            len({k for _,k in rows})==len(rows),'unknown cache keys')
    return [k for _,k in rows]


def check_module(lines,rate):
    text='\n'.join(lines)
    require(text.count('OpEntryPoint Fragment ')==text.count('OpKill')==1 and
            not any(x in text for x in ('EarlyFragmentTests','DepthReplacing','SampleMask',
                                        'OpDemoteToHelperInvocation','OpTerminateInvocation')),
            'wrong termination or coverage')
    explicit=[line for line in lines if 'OpImageSampleExplicitLod' in line]
    if rate=='Canopy':
        require(len(explicit)==1 and ' Lod ' in explicit[0] and 'OpDPd' not in text and
                text.count('OpImageSampleImplicitLod')==2 and text.index('OpKill')<text.index('OpImageSampleExplicitLod')
                and text.rindex('OpImageSampleImplicitLod')<text.index('OpKill'),'wrong mask sampling')
        return
    require(len(explicit)==(2 if rate else 0) and all(' Grad ' in line for line in explicit) and
            text.count('OpImageSampleImplicitLod')+len(explicit)==3,'unexpected texture samples')
    before,after=text.split('OpKill')
    require('OpImageSampleImplicitLod' not in after and 'OpImageSampleExplicitLod' not in before,
            'unexpected sample order in pinned compiler')
    if rate:
        for axis in ('x','y'):
            require(before.count('OpDPd'+axis+rate)==2 and 'OpDPd'+axis not in after,'incorrect derivative rate')


def modules(name,hashes,mode):
    for choice in (0,1+PROOFS.index(mode)):
        require(choice<len(hashes),'missing cache key')
        file=module(cache(name),hashes[choice])
        subprocess.run(['spirv-val','--target-env','vulkan1.2',str(file)],check=True)
        check_module(disassembled(file),('','Fine','Coarse','Canopy')[choice])


def readback(text,size,mode):
    stage=mode.partition('-')[0].title()
    count=text.count(stage+'Stage grass ready proof=1')
    require(count>0 and count==text.count('EarlyCompiled bytes=3128') and
            count==len(re.findall(r'^(?:Early|Fog|Dual|Fine|Coarse|Canopy|Mask|Wave|Quad)Stage ',text,re.M))
            and 'EarlySkipped' not in text and 'shader compile failed' not in text,'wrong shader set')
    rows=read_replays(text,size)
    require(all(r.pass_id==405 and r.blend==1 and r.program_bytes==652 and r.func==5 for r in rows),
            'wrong grass program')
    require(any(r.touched and r.ref_repeat is not None for r in rows),'missing stable visible control')
    if stage=='Canopy':
        receipt=re.findall(r'^CanopyChecks original=(\d+) candidate=(\d+)$',text,re.M)
        require(len(receipt)==text.count('CanopyChecks')==1 and min(map(int,receipt[0]))>=len(rows),
                'missing mask worker confirmation')
    return dict(draws=len(rows),visible=sum(bool(r.touched) for r in rows),
                colour=sum(r.colour_diff for r in rows),depth=sum(r.depth_diff for r in rows),
                unstable=sum(any(r[7:11]) for r in rows),mismatches=sum(any(r[5:]) for r in rows))


def bindings(data):
    span=struct.Struct('<24I')
    require(0<len(data)<=4096*span.size and not len(data)%span.size,'bad gradient spans')
    counts={}
    for draws,verts,*states in span.iter_unpack(data):
        require(draws and verts>=draws*3,'missing gradient draw')
        key=tuple(states)
        counts[key]=counts.get(key,0)+draws
    return [dict(draws=n,first=k[:11],second=k[11:]) for k,n in counts.items()]


def inspect(run,meta,hashes):
    require(meta['fork']==FORK and meta['upstream']==UPSTREAM and meta['scenario']=='paired'
            and meta['exit']==0 and meta['binary']==plan.digest(run/'bin/Oblivion') and
            meta['assets']==plan.digest(ROOT/'assets.json'),'failed launch or drift')
    template=(ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes()==settings(preset(template,True,meta['vr']),meta),'wrong settings')
    text=(run/'stdout.log').read_text(errors='replace')
    render_thread(text,'RenderThread=1')
    require(' quit\n' in (run/'bin/Harness.log').read_text() and 'RT watchdog:' not in text,'incomplete proof')
    modules(run.name,hashes,meta['gradient'])
    result=readback(text,plan.EYE if meta['vr'] else plan.DESKTOP,meta['gradient'])
    result['bindings']=bindings((run/'bin/gradient-bindings.bin').read_bytes())
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('keys',type=Path)
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    hashes=keys(args.keys.read_text())
    results,shared,times={},{},[]
    for name in args.names:
        run=ROOT/'runs'/name
        require(run.name==name and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
        meta=json.loads((run/'meta.json').read_text())
        for field in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner'):
            require(shared.setdefault(field,meta[field])==meta[field],field+' drift')
        times.append((meta['started'],meta['finished']))
        results[name]=inspect(run,meta,hashes)
    times.sort()
    require(all(a<b for a,b in times) and all(a[1]<b[0] for a,b in zip(times,times[1:])),'overlap')
    print(json.dumps(results,indent=2))
    require(all(r['visible']>=3 and not r['mismatches'] for r in results.values()),'insufficient or changed samples')


if __name__=='__main__':
    main()
