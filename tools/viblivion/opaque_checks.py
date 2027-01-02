"""Verify the standalone opaque grass experiment and its colour/depth controls."""
import re

from bench_frames import require
from bench_plan import apply_settings

COUNTERS = ('order-count','depth-near-count')
LIVE = ('opaque','order','depth-grass','depth-equal','depth-near',*COUNTERS)
PROOFS = tuple(k+'-proof' for k in LIVE if k not in COUNTERS)
TRIALS = LIVE+PROOFS


def settings(ini,meta):
    phase = meta.get('shader_pairs',0)
    proof = meta['opaque'] in TRIALS and meta['opaque'].endswith('-proof')
    ordered = meta['opaque'] in ('order','order-proof','order-count')
    require(meta['opaque'] in TRIALS and meta['engine']=='native' and meta['options']=='RenderThread=1' and
            not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous','mask',
                                          'presurvey','placement','grass_survey','tile','early','dual','quad',
                                          'wave','fog','fragment_probe','grass_fixed')), 'mixed grass experiments')
    require(phase in (0,1,2) and (not phase or (meta['profile'] and not meta.get('validation'))) and
            not (proof and (meta['profile'] or meta.get('validation'))), 'bad opaque proof or profile')
    if meta['opaque'] in COUNTERS:
        require(phase in (1,2),'counts require both paths')
        ini=apply_settings(ini,{'Display':{'bBenchFragmentProbe':1}})
    key = 'bBenchOrderGrass' if ordered else 'bBenchOpaqueGrass'
    if meta['opaque'].startswith('depth-'):
        ini=apply_settings(ini,{'Display':{'bBenchDepthGrass':1}})
    if meta['opaque'].startswith(('depth-equal','depth-near')):
        ini=apply_settings(ini,{'Display':{'bBenchEqualGrass':1}})
    if meta['opaque'].startswith('depth-near'):
        require(meta['vr'],'near grass trial requires two views')
        ini=apply_settings(ini,{'Display':{'bBenchNearGrass':1}})
    return apply_settings(ini,{'Display':{key:1,'bBenchOpaqueProof':int(proof),
                                          'iBenchVegetationPairs':phase}})


def stats(log,proof=False,phase=0,ordered=False,seed=False,equal=False):
    rows = re.findall(r'^OpaqueStats seen=(\d+) eligible=(\d+) drawn=(\d+) fallback=(\d+) triangles=(\d+)$',log,re.M)
    require(len(rows)==log.count('OpaqueStats')==1, 'missing blend trial')
    seen,eligible,drawn,fallback,triangles=map(int,rows[0])
    depth=re.findall(r'^DepthSeed drawn=(\d+) rejected=(\d+)$',log,re.M)
    require(len(depth)==log.count('DepthSeed')==int(seed),'missing or unexpected depth draws')
    if seed:
        require(tuple(map(int,depth[0]))==(drawn,0) and not ordered,'invalid depth draw count')
    matches=re.findall(r'^DepthEqual drawn=(\d+)$',log,re.M)
    require(len(matches)==log.count('DepthEqual')==int(equal) and
            (not equal or (seed and int(matches[0])==drawn)),'missing or invalid equal test')
    require(seen>=eligible>0 and not fallback and 0<drawn<=triangles,'invalid blend receipts')
    require(('OpaqueInput' in log)==('OpaqueProof' in log)==('OpaqueRepeat' in log)==proof and
            'AlphaProof' not in log and 'GeometryProof' not in log and
            (proof or 'DepthView' not in log),'unexpected readback')
    order=re.findall(r'^OrderActive commands=(\d+) moved=(\d+)$',log,re.M)
    require(len(order)==log.count('OrderActive')==int(ordered),'wrong grass order mode')
    if ordered:
        commands,moved=map(int,order[0])
        require(commands==drawn and 2*commands<=moved<=225*commands,'bad permutation receipt')
    if phase:
        require(drawn<eligible and not proof,'missing blend control')
    elif proof:
        require(drawn==eligible+log.count('OpaqueRepeat'),'missing repeated draw')
    else:
        require(drawn==eligible,'wrong blend count')
    return seen,eligible,drawn,triangles


def compare(log,size,ordered=False,seed=False,equal=False,near=False):
    summary=stats(log,True,ordered=ordered,seed=seed,equal=equal)
    repeats=re.findall(r'^OpaqueRepeat ref=(\d+) refZ=(\d+) test=(\d+) testZ=(\d+)$',log,re.M)
    require(len(repeats)==log.count('OpaqueRepeat')==1 and not any(map(int,repeats[0])), 'unstable blend replay')
    rows=re.findall(r'^OpaqueProof size=(\d+)x(\d+) vertices=(\d+) triangles=(\d+) touched=(\d+) colour=(\d+) depth=(\d+)$',log,re.M)
    require(rows and len(rows)==log.count('OpaqueProof'), 'missing replay')
    hits=0
    for row in rows:
        w,h,v,n,changed,dc,dz=map(int,row)
        step={6840:10,9120:20}.get(v)
        require((w,h)==size and step and 0<n<=step*228 and not n%step, 'wrong replay geometry')
        require(not dc and not dz and changed<=w*h*8,'blend result changed')
        hits+=bool(changed)
    require(hits>=2,'insufficient visible grass')
    views=re.findall(r'^DepthView eye=([01]) visible=([01])$',log,re.M)
    require(len(views)==log.count('DepthView')==(len(rows) if near else 0),'missing eye coverage')
    if near:
        require(equal and {eye for eye,hit in views if hit=='1'}=={'0','1'},'no visible sample in one eye')
        require(all(bool(int(row[4]))==bool(int(view[1])) for row,view in zip(rows,views)),
                'eye visibility mismatch')
    return summary,len(rows),hits
