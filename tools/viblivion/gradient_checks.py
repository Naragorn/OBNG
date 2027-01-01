"""Private, proof-only texture gradient settings."""
from bench_frames import require
from bench_plan import apply_settings

PROOFS=('fine-proof','coarse-proof','canopy-proof')


def settings(template,meta):
    require(meta['engine']=='native' and meta['options']=='RenderThread=1' and meta['gradient'] in PROOFS and
            not any(meta.get(k) for k in ('profile','shader_pairs','validation','fragment_probe','coverage',
                'grass_survey','release','opaque','tile','geometry','placement','presurvey','previous',
                'reference','early','alpha','wave','mask','dual','quad','fog')), 'gradient proof only')
    rate=1+PROOFS.index(meta['gradient'])
    return apply_settings(template,{'Display':{'iBenchGrassGradients':rate,'bBenchEarlyProof':1}})
