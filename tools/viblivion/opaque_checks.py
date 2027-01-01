"""Verify the standalone opaque grass experiment and its colour/depth controls."""
import re

from bench_frames import require
from bench_plan import apply_settings

TRIALS = ('opaque','opaque-proof')
LIVE = TRIALS[:1]


def settings(ini,meta):
    phase = meta.get('shader_pairs',0)
    proof = meta['opaque']=='opaque-proof'
    require(meta['opaque'] in TRIALS and meta['engine']=='native' and meta['options']=='RenderThread=1' and
            not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous','mask',
                                          'presurvey','placement','grass_survey','tile','early','dual','quad',
                                          'wave','fog','fragment_probe','grass_fixed')), 'mixed grass experiments')
    require(phase in (0,1,2) and (not phase or (meta['profile'] and not meta.get('validation'))) and
            not (proof and (meta['profile'] or meta.get('validation'))), 'bad opaque proof or profile')
    return apply_settings(ini,{'Display':{'bBenchOpaqueGrass':1,'bBenchOpaqueProof':int(proof),
                                          'iBenchVegetationPairs':phase}})


def stats(log,proof=False,phase=0):
    rows = re.findall(r'^OpaqueStats seen=(\d+) eligible=(\d+) drawn=(\d+) fallback=(\d+) triangles=(\d+)$',log,re.M)
    require(len(rows)==log.count('OpaqueStats')==1, 'missing blend trial')
    seen,eligible,drawn,fallback,triangles=map(int,rows[0])
    require(seen>=eligible>0 and not fallback and 0<drawn<=triangles,'invalid blend receipts')
    require(('OpaqueInput' in log)==('OpaqueProof' in log)==('OpaqueRepeat' in log)==proof and
            'AlphaProof' not in log and 'GeometryProof' not in log,'unexpected readback')
    if phase:
        require(drawn<eligible and not proof,'missing blend control')
    elif proof:
        require(drawn==eligible+log.count('OpaqueRepeat'),'missing repeated draw')
    else:
        require(drawn==eligible,'wrong blend count')
    return seen,eligible,drawn,triangles


def compare(log,size):
    summary=stats(log,True)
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
    return summary,len(rows),hits
