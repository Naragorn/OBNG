"""Verify asynchronous shader activation from the private compiler log."""
import re

from bench_frames import require
from bench_plan import apply_settings
from paired_plan import EARLY


def probe_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and meta.get('early') in (None, 'early') and not any(meta.get(k) for k in
            ('geometry', 'alpha', 'release', 'reference', 'previous', 'validation')), 'mixed probe')
    return apply_settings(ini, {'Display': {'bBenchFragmentProbe': 1}})


def activation(text, mode):
    require(mode in EARLY, 'unknown early shader trial')
    expected = {'grass', 'leaves'}
    if mode in ('early-grass', 'early-leaves'):
        expected = {mode.split('-')[1]}
    ready = re.findall(r'^EarlyStage (grass|leaves) ready proof=([01])$', text, re.M)
    proof = mode == 'early-proof'
    require(len(ready) == text.count('EarlyStage ') and 'shader compile failed' not in text
            and 'shader translation failed' not in text, 'unexpected shader fallback')
    require({kind for kind, _ in ready} == expected and all(int(v) == proof for _, v in ready),
            'missing or unexpected shader route')
    require(('AlphaProof' in text) == proof, 'readback and timing mixed')
