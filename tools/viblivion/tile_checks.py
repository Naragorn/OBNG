"""Check the per-draw scissor trial without admitting shader changes or replay artifacts."""
import re
from bench_frames import require
from bench_plan import apply_settings
from vegetation_checks import selected

LIVE = ('tile512','tile1024')
TRIALS = LIVE + tuple(t+'-proof' for t in LIVE)


def edge(mode):
    require(mode in TRIALS, 'unknown tile variant')
    return int(mode.partition('-')[0][4:])


def tile_ini(ini, meta):
    require(meta['engine'] == 'native' and meta['options'] == 'RenderThread=1' and not selected(meta)
            and not any(meta.get(k) for k in ('geometry','coverage','alpha','release','reference','previous','fragment_probe')),
            'standalone tile trial required')
    mode = meta['tile']
    proof = mode.endswith('-proof')
    phase = meta.get('shader_pairs')
    require(not proof or not (phase or meta['profile'] or meta.get('validation')), 'tile proof requires plain capture')
    controls = {'iBenchGrassTile': edge(mode), 'bBenchEarlyProof': int(proof)}
    if phase is not None:
        require(phase in (1,2) and meta['profile'] and not meta.get('validation'), 'invalid tile pair')
        controls['iBenchVegetationPairs'] = phase
    return apply_settings(ini, {'Display': controls})


def draws(width, height, size):
    return ((width+size-1)//size)*((height+size-1)//size)


def summary(log, proof, expected):
    entries = re.findall(r'^TileSummary split=(\d+) extra=(\d+)$',log,re.M)
    require(len(entries) == log.count('TileSummary') == 1, 'missing tile summary')
    require(('TileBind' in log) == ('AlphaProof' in log) == proof, 'unexpected readback')
    split, extra = map(int,entries[0])
    require(split and 2 <= expected <= 64 and extra == split*(expected-1), 'invalid tile totals')
    return split, extra


def receipts(log, expected, pairs):
    rows = re.findall(r'^TileBind reference=([01]) eligible=1 draws=(\d+)$',log,re.M)
    require(pairs and len(rows) == log.count('TileBind') == 2*pairs, 'missing or ineligible tile comparison')
    require(rows == [('1','1'),('0',str(expected))]*pairs, 'unexpected tile sequence')
