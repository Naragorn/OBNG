"""Verify asynchronous shader activation from the private compiler log."""
import re

from bench_frames import require
from bench_plan import apply_settings
from paired_plan import EARLY, FOG


def coverage_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('geometry', 'alpha', 'fog', 'early', 'fragment_probe',
                                             'shader_pairs', 'release', 'reference', 'previous', 'validation')),
            'mixed coverage control')
    return apply_settings(ini, {'Display': {'bBenchAlphaCoverage': 1}})


def probe_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and meta.get('early') in (None, 'early') and not any(meta.get(k) for k in
            ('geometry', 'coverage', 'alpha', 'fog', 'shader_pairs', 'release', 'reference', 'previous', 'validation')), 'mixed probe')
    return apply_settings(ini, {'Display': {'bBenchFragmentProbe': 1}})


def pair_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and (meta.get('early'), meta.get('fog')) in (('early', None), (None, 'fog'))
            and meta.get('shader_pairs') in (1,2) and not any(meta.get(k) for k in
            ('geometry', 'coverage', 'alpha', 'fragment_probe', 'release', 'reference', 'previous', 'validation')),
            'mixed shader pairs')
    return apply_settings(ini, {'Display': {'iBenchVegetationPairs': meta['shader_pairs']}})


def activation(text, mode):
    require(mode in EARLY+FOG, 'unknown shader trial')
    family, _, suffix = mode.partition('-')
    expected = {suffix} if suffix in ('grass','leaves') else {'grass', 'leaves'}
    label = family.title()+'Stage '
    ready = re.findall(r'^'+label+r'(grass|leaves) ready proof=([01])$', text, re.M)
    proof = suffix == 'proof'
    require(len(ready) == text.count('EarlyStage ')+text.count('FogStage ') and 'shader compile failed' not in text
            and 'shader translation failed' not in text, 'unexpected shader fallback')
    require({kind for kind, _ in ready} == expected and all(int(v) == proof for _, v in ready),
            'missing or unexpected shader route')
    require(('AlphaProof' in text) == proof, 'readback and timing mixed')
    require(('FogBind ' in text) == (family == 'fog' and proof), 'missing or unexpected fog replay')


def fog_bindings(text, count):
    pattern = r'^FogBind reference=([01]) alpha=(\d+) enabled=([01]) table=(\d+) key=(\d+)$'
    rows = [tuple(map(int, row)) for row in re.findall(pattern, text, re.M)]
    require(count and len(rows) == count*2 == text.count('FogBind '), 'missing fog binding')
    keys = []
    for ref, test in zip(rows[::2], rows[1::2]):
        original, alpha, enabled, table, key = ref
        require(original and not test[0] and ref[1:4] == test[1:4] and key == alpha and alpha in (1,5,7),
                'mismatched reference')
        selector = 16 if not enabled else 32 if table == 0 else 0
        require(test[4] == (alpha | selector), 'wrong fog program')
        keys.append(test[4])
    require(all(k >= 16 for k in keys), 'fallback in proof')
    return keys


def compiled_programs(text):
    sizes = {int(size) for size in re.findall(r'^EarlyCompiled bytes=(\d+)$', text, re.M)}
    require(sizes == {1861, 2109, 2608, 3128, 3221, 3762}, 'incomplete private vegetation program set')
    return sorted(sizes)
