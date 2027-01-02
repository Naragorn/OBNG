"""Check what reached the graphics worker, separately from eye submission."""
from itertools import pairwise
import argparse
import json
import re
import struct

from bench_frames import CAPACITY, ROW, require, window
import bench_plan as plan
from bench_report import renderer
from merge_xr import FORK, ROOT, UPSTREAM
from paired_checks import native_script, render_thread
from paired_plan import WINDOWS, preset
from paired_validation import validation


def trace(path):
    data = path.read_bytes()
    require(len(data)==CAPACITY*ROW.size,'truncated multiview trace')
    n = ROW.unpack_from(data)[1]
    require(0 < n < CAPACITY,'invalid multiview count')
    rows = list(ROW.iter_unpack(memoryview(data)[ROW.size:(n+1)*ROW.size]))
    require(all(a[0]<b[0] for a,b in pairwise(rows)),'multiview clock reversal')
    require(all(t>0 and paired>=0 and solo>=0 and 0<total and 2*paired+solo<=total
                for t,paired,solo,total in rows),'impossible draw count')
    return rows


def summary(rows,start,end,expected):
    frames = [r for r in window(rows,start,end) if start <= r[0] <= end]
    require(frames and expected>0 and abs(len(frames)-expected)<=2,'unmatched multiview and XR traces')
    require(all(r[1] for r in frames),'no paired draws or dual-pass fallback during measurement')
    n = len(frames)
    pairs,solo,total = (sum(r[i] for r in frames) for i in (1,2,3))
    return dict(frames=n,paired=pairs/n,one_eye=solo/n,original=total/n,remaining=(total-pairs)/n)


def activation(run,meta,options):
    folder = run/'bin'
    path = folder/'multiview.bin'
    mode = meta.get('multiview')
    require(path.is_file()==bool(mode),'unexpected or missing multiview trace')
    if not mode and not meta.get('pre-mv'):
        return options,None
    require(meta['vr'] and not meta['profile'] and options=='RenderThread=1','standalone XR required')
    log = (folder/'RHI.log').read_text(errors='replace')
    require('failed to place the uniform group' not in log,'lost uniform upload')
    if meta.get('pre-mv'):
        require(not mode and meta['binary']==plan.digest(ROOT/'Oblivion.clear'),'unverified baseline')
        return options+'+pre-mv',None
    require(mode=='mv' and log.count('Multiview: enabled mask=3 proof=0')==1,
            'missing stereo mode or diagnostic run')
    return options+'+multiview',trace(path)


def verify(text,origin):
    samples = {}
    repeat = None
    for row in text.splitlines():
        if row.startswith('MvRepeat '):
            control = re.fullmatch(r'MvRepeat layer=([01]) exact=1',row)
            require(control and repeat is None,'invalid original replay: '+row)
            repeat = int(control[1])
            continue
        if not row.startswith('MvProof '):
            continue
        fields = re.fullmatch(r'MvProof time=(\d+\.\d+) layer=([01]) pixels=(\d+) pairs=(\d+) '
                              r'hdr=(\d+) z=(\d+) stencil=(\d+) changed=(\d+) delta=(\d+)',row)
        require(fields,'malformed proof')
        time = float(fields[1])-origin
        layer,pixels,pairs,hdr,z,stencil,changed,delta = map(int,fields.groups()[1:])
        require(repeat == layer,'missing original replay for eye')
        repeat = None
        require(pixels == plan.EYE[0]*plan.EYE[1] and pairs>0,'missing multiview coverage')
        require(not any((hdr,z,stencil,changed,delta)),'attachment mismatch: '+row)
        require((time,layer) not in samples,'duplicate eye')
        samples[time,layer] = pairs
    for name,start,end in (('market',18,36),('road',52,70)):
        times = {time for time,_ in samples if start<=time<end}
        require(len(times)==2 and all(samples.get((t,0))==samples.get((t,1)) for t in times),
                'missing proof pairs: '+name)
    require(len(samples)==8 and repeat is None,'extra readback')
    return len(samples)


def proof_run(run):
    meta = json.loads((run/'meta.json').read_text())
    require(meta['exit']==0 and meta['multiview']=='mv-proof' and meta['vr'] and not meta['profile']
            and meta['fork']==FORK and meta['upstream']==UPSTREAM and meta['scenario']=='paired'
            and meta['options']=='RenderThread=1' and not meta.get('validation'),
            'expected an isolated XR proof run')
    folder = run/'bin'
    base = ROOT/'input/Oblivion_default.ini'
    require(meta['assets']==plan.digest(ROOT/'assets.json') and plan.digest(base)==plan.INI_SHA
            and meta['binary']==plan.digest(folder/'Oblivion'),'proof input drift')
    ini = preset(base.read_bytes(),True,True,False)
    flags = dict(bVulkanMultiview=1,bMultiviewTrace=1,bMultiviewProof=1)
    require((run/'start.ini').read_bytes()==plan.apply_settings(ini,{'VR':flags}),'proof settings drift')
    renderer(folder,True,False,mirror_size='4036x3376')
    log = (folder/'RHI.log').read_text(errors='replace')
    require(log.count('Multiview: enabled mask=3 proof=1')==1 and 'failed to place the uniform group' not in log,
            'multiview unavailable')
    start,_ = native_script((folder/'Harness.log').read_text(errors='replace'))
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text,meta['options'])
    return verify(text,start/1e9)


def diagnostic(run):
    meta = json.loads((run/'meta.json').read_text())
    mode = meta['validation']
    require(meta['exit']==0 and mode in ('core','sync') and meta['multiview']=='mv-'+mode
            and meta['vr'] and not meta['profile'],'wrong validation mode')
    folder = run/'bin'
    log = (folder/'RHI.log').read_text(errors='replace')
    require(f'validation layer enabled ({mode})' in log and 'failed to place the uniform group' not in log
            and log.count('Multiview: enabled mask=3 proof=0')==1,'missing multiview validation')
    warnings = validation((folder/'VkValidation.log').read_text(errors='replace'))
    times = (folder/'Harness.log').read_text(errors='replace')
    origin, = re.findall(r'^(\d+\.\d+) in world$',times,re.M)
    require(' quit\n' in times,'missing shutdown')
    rows = trace(folder/'multiview.bin')
    for (lo,hi),shot in zip(WINDOWS.values(),(18,52),strict=True):
        counts = [n for t,n,_,_ in rows if lo<=t/1e9-float(origin)<=hi]
        require(counts and min(counts)>0,'no multiview during validation')
        hashes = set()
        for side in ('left','right'):
            path = folder/f'HarnessShot_{shot}_{side}.png'
            with path.open('rb') as stream:
                head = stream.read(24)
            require(head.startswith(b'\x89PNG\r\n\x1a\n') and struct.unpack('>II',head[16:])==tuple(plan.EYE),
                    'unexpected eye image')
            hashes.add(plan.digest(path))
        require(len(hashes)==2,'duplicated eye image')
    return warnings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    args = parser.parse_args()
    require(re.fullmatch('[a-zA-Z0-9_-]+',args.run),'bad name')
    run = ROOT/'runs'/args.run
    if json.loads((run/'meta.json').read_text()).get('validation'):
        print('Validated multiview with',diagnostic(run),'warnings')
        return
    count = proof_run(run)
    print(count,'matching HDR, depth and stencil images')


if __name__ == '__main__':
    main()
