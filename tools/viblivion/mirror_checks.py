"""Keep VR mirror scratch copies separate from timing launches."""
import re
from bench_frames import require
from bench_plan import apply_settings,EYE

PROOF='mirror-proof'


def settings(template,meta):
    require(meta['engine']=='native' and meta['vr'] and meta.get('mirror')==PROOF and
            meta['options']=='RenderThread=1' and not any(meta.get(k) for k in (
                'shader_pairs','validation','fragment_probe','coverage','grass_survey','release',
                'opaque','tile','geometry','placement','presurvey','previous','reference','early','alpha',
                'wave','mask','dual','quad','fog','gradient','clear','profile','post_trace')),
            'standalone mirror control required')
    return apply_settings(template,{'Display':{'bBenchMirrorProof':1}})


def differences(text):
    pattern=(r'^MirrorProof id=(\d+) size=(\d+)x(\d+) bytes=(\d+) nonzero=(\d+) '
             r'rgb=(\d+) alpha=(\d+) max=(\d+)$')
    rows=[tuple(map(int,m)) for m in re.findall(pattern,text,re.M)]
    require(len(rows)==text.count('MirrorProof ')==text.count('MirrorState ')==6,'incomplete mirror control')
    for index,(i,w,h,n,active,rgb,alpha,maximum) in enumerate(rows):
        require(i==index and (w,h)==tuple(EYE) and n==w*h*4 and 0<active<=n,'wrong target')
        require(rgb<=w*h*3 and alpha<=w*h and maximum<=255 and bool(rgb+alpha)==bool(maximum),'invalid counts')
    return rows
