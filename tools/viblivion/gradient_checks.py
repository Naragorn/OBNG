"""Guard the private shadow lookup paths and their readback diagnostics."""
import re

from bench_frames import require
from bench_plan import apply_settings

PROOFS=('fine-proof','coarse-proof','canopy-proof')
LIVE=('coarse','canopy')


def settings(template,meta):
    mode=meta['gradient']
    proof=mode in PROOFS
    phase=meta.get('shader_pairs',0)
    require(meta['engine']=='native' and meta['options']=='RenderThread=1' and (proof or mode in LIVE) and
            not any(meta.get(k) for k in ('post_trace','fragment_probe','coverage','grass_survey','release',
                'opaque','tile','geometry','placement','presurvey','previous','reference','early','alpha',
                'wave','mask','dual','quad','fog')), 'standalone shadow lookup path required')
    require(phase in (0,1,2) and (not phase or (meta.get('profile') and not meta.get('validation'))) and
            not (proof and (meta.get('profile') or phase or meta.get('validation'))),'diagnostic overlap')
    rate=1+PROOFS.index(mode if proof else mode+'-proof')
    values={'iBenchGrassGradients':rate,'bBenchEarlyProof':int(proof)}
    if phase:
        values['iBenchVegetationPairs']=phase
    return apply_settings(template,{'Display':values})


def activation(text,mode,phase=0):
    names=('Fine','Coarse','Canopy')
    count=sum(text.count(label+'Stage ') for label in names)
    if mode is None:
        require(not count and 'ShadowReceipts ' not in text and 'CanopyChecks ' not in text,'unexpected shadow shader')
        return
    require(mode in LIVE and not any(k in text for k in ('EarlyCompiled','AlphaProof','EarlySample',
            'CanopyChecks','shader compile failed','shader translation failed')), 'unexpected readback or failure')
    ready=re.findall('^'+mode.title()+'Stage grass ready proof=0$',text,re.M)
    require(count>0 and len(ready)==count,'wrong shadow shader')

    rows=re.findall(r'^ShadowReceipts original=(\d+) candidate=(\d+) fallback=(\d+)$',text,re.M)
    require(len(rows)==text.count('ShadowReceipts')==1,'missing shadow submission counters')
    ref,candidate,fallback=map(int,rows[0])
    require(candidate>0 and not fallback and bool(ref)==bool(phase),'shadow submission mismatch')
