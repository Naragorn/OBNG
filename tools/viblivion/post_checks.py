"""Settings for diagnostic draw timings in the post and other passes."""
from bench_frames import require
from bench_plan import apply_settings


def settings(template,meta):
    require(meta['engine']=='native' and meta['profile'] and meta.get('post_trace') is True and
            meta['options']=='RenderThread=1' and not any(meta.get(k) for k in (
                'shader_pairs','validation','fragment_probe','coverage','grass_survey','release',
                'opaque','tile','geometry','placement','presurvey','previous','reference','early',
                'alpha','wave','mask','dual','quad','fog','gradient')), 'standalone post trace required')
    return apply_settings(template,{'Display':{'bBenchPostTrace':1}})
