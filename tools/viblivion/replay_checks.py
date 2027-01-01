"""Replay both modules again on the first visible draw of each kind and on mismatch."""
import re
from bench_frames import require
from guarded_overlay import replace


def install(text):
    site = 'static bool compareAlpha('
    text = replace(text, site, '#include "AlphaStability.inc"\n'+site)
    old = '''    const auto diff = differences(reference, colour.read(d, false, 0xaa));
    const auto dz = differences(z, depth.read(d, false, 0xaa));'''
    return replace(text, old, '''    const auto second = colour.read(d, false, 0xaa);
    const auto secondZ = depth.read(d, false, 0xaa);
    const auto diff = differences(reference, second);
    const auto dz = differences(z, secondZ);
    const bool blend = bool(d.m_kApi.rs[D3DRS_ALPHABLENDENABLE]);
    if (::vegetation::proof() && repeatSample(tag, blend, touched != 0, diff || dz))
        repeatAlpha(d, tag, blend, colour, depth, reference, z, second, secondZ,
                    type, base, minimum, vertices, draw);''')


def receipts(text):
    pairs = []
    pending = None
    for line in text.splitlines():
        if line.startswith('EarlySample '):
            match = re.fullmatch(r'EarlySample tag=(15|406) bytes=\d+ blend=([01])', line)
            require(match and pending is None, 'incomplete replay sample')
            pending = match.groups()
        if 'ReplayCheck' in line:
            match = re.fullmatch(r'ReplayCheck tag=(15|406) blend=([01]) ref=0 refZ=0 test=0 testZ=0 cross=0', line)
            require(match and match.groups() == pending, 'unstable or unmatched draw: '+line)
            pairs.append(pending)
        if 'AlphaProof ' in line:
            pending = None
    require(pending is None, 'unterminated replay sample')
    return pairs
