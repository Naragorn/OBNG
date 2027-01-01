"""Verify asynchronous shader activation from the private compiler log."""
import re

from bench_frames import require
from bench_plan import apply_settings
from paired_plan import EARLY, FOG, QUAD


DUAL = ('dual', 'dual-proof')
WAVE = ('wave', 'wave-grass', 'wave-leaves', 'wave-proof')
MASK = ('mask', 'mask-proof')
COMBINED = ('early', 'quad', 'dual', 'wave', 'mask')


def selected(meta):
    trial = None
    for key, modes in (('early',EARLY), ('fog',FOG), ('quad',QUAD), ('dual',DUAL), ('wave',WAVE), ('mask',MASK)):
        mode = meta.get(key)
        if mode is not None:
            require(mode in modes and trial is None, 'unknown or mixed vegetation paths')
            trial = mode
    return trial


def dual_ini(ini, meta):
    mode = selected(meta)
    require(mode in DUAL and meta['engine'] == 'native' and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous')),
            'standalone dual-depth trial required')
    proof = mode == 'dual-proof'
    require(not proof or not any(meta.get(k) for k in ('profile','shader_pairs','fragment_probe','validation')),
            'dual-depth proof cannot be profiled')
    return apply_settings(ini, {'Display': {'bBenchDualDepth': 1, 'bBenchEarlyProof': int(proof)}})


def mask_ini(ini, meta):
    mode = selected(meta)
    require(mode in MASK and meta['engine'] == 'native' and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous',
                                              'presurvey','placement','grass_survey','tile')),
            'standalone sample mask trial required')
    proof = mode == 'mask-proof'
    require(not proof or not any(meta.get(k) for k in ('profile','shader_pairs','fragment_probe','validation')),
            'mask proof cannot be profiled')
    return apply_settings(ini, {'Display': {'bBenchSampleCoverage': 1, 'bBenchEarlyProof': int(proof)}})


def wave_ini(ini, meta):
    mode = selected(meta)
    require(mode in WAVE and meta['engine'] == 'native' and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous')),
            'standalone wave trial required')
    proof = mode == 'wave-proof'
    require(not proof or not any(meta.get(k) for k in ('profile','shader_pairs','fragment_probe','validation')),
            'wave proof cannot be profiled')
    return apply_settings(ini, {'Display': {'bBenchWaveGrass': int(mode != 'wave-leaves'),
                                            'bBenchWaveLeaves': int(mode != 'wave-grass'),
                                            'bBenchEarlyProof': int(proof)}})


def wave_bindings(text, count):
    pattern = r'^WaveBind reference=([01]) key=(\d+)$'
    rows = [tuple(map(int, row)) for row in re.findall(pattern, text, re.M)]
    require(count and len(rows) == count*2 == text.count('WaveBind '), 'missing wave binding')
    for (original, key), (candidate, actual) in zip(rows[::2], rows[1::2]):
        require(original and not candidate and key == 1 and actual == key+128, 'wrong fragment key')
    return len(rows)//2


def coverage_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and not any(meta.get(k) for k in ('geometry', 'alpha', 'fog', 'early', 'quad', 'dual', 'wave', 'mask', 'fragment_probe',
                                             'shader_pairs', 'release', 'reference', 'previous', 'validation')),
            'mixed coverage control')
    return apply_settings(ini, {'Display': {'bBenchAlphaCoverage': 1}})


def probe_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and selected(meta) in (None,*COMBINED)
            and not any(meta.get(k) for k in
            ('geometry', 'coverage', 'alpha', 'fog', 'shader_pairs', 'release', 'reference', 'previous', 'validation')), 'mixed probe')
    return apply_settings(ini, {'Display': {'bBenchFragmentProbe': 1}})


def pair_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['profile'] and meta['options'] == 'RenderThread=1'
            and selected(meta) in (*COMBINED,'fog')
            and meta.get('shader_pairs') in (1,2) and not any(meta.get(k) for k in
            ('geometry', 'coverage', 'alpha', 'fragment_probe', 'release', 'reference', 'previous', 'validation')),
            'mixed shader pairs')
    return apply_settings(ini, {'Display': {'iBenchVegetationPairs': meta['shader_pairs']}})


def activation(text, mode):
    require(mode in EARLY+FOG+QUAD+DUAL+WAVE+MASK, 'unknown shader trial')
    family, _, suffix = mode.partition('-')
    expected = {suffix} if suffix in ('grass','leaves') else {'grass', 'leaves'}
    programs = {('Early' if family == 'quad' and k == 'leaves' else family.title(), k) for k in expected}
    ready = re.findall(r'^(Early|Fog|Quad|Dual|Wave|Mask)Stage (grass|leaves) ready proof=([01])$', text, re.M)
    proof = suffix == 'proof'
    require(len(ready) == sum(text.count(k+'Stage ') for k in ('Early','Fog','Quad','Dual','Wave','Mask'))
            and 'shader compile failed' not in text
            and 'shader translation failed' not in text, 'unexpected shader fallback')
    require({(k,kind) for k,kind,_ in ready} == programs and all(int(v) == proof for _,_,v in ready),
            'missing or unexpected shader route')
    require(('AlphaProof' in text) == proof, 'readback and timing mixed')
    require(('WaveBind ' in text) == (family == 'wave' and proof), 'missing or unexpected wave replay')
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
