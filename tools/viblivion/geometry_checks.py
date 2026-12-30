"""Reject inactive ports, diagnostic timings and missing or different readbacks."""

import re
from bench_frames import require

COUNTS = re.compile(r'^Geometry (layer|fused|grass) draws=(\d+) changed=(\d+) empty=(\d+) '
                    r'faces=(\d+) removed=(\d+)$', re.M)
PAIR = re.compile(r'^GeometryProof (layer|fused|grass) (\d+)x(\d+) kept=(\d+) touched=(\d+) '
                  r'colour=(\d+) depth=(\d+)$', re.M)


def counters(text, variant):
    require(variant in ('land', 'grass', 'both', 'proof'), 'unknown geometry option')
    require(('GeometryProof ' in text) == (variant == 'proof'), 'proof or timing mismatch')
    rows = COUNTS.findall(text)
    require(len(rows) == 3 and len(set(row[0] for row in rows)) == 3, 'missing or repeated geometry totals')
    results = {}
    for kind, *values in rows:
        draws, changes, empty, faces, removed = map(int, values)
        active = variant != ('land' if kind == 'grass' else 'grass')
        require(0 <= empty <= changes <= draws and 0 <= removed <= faces, 'invalid geometry totals')
        require(removed > 0 and changes > 0 if active else draws == faces == 0, 'wrong route '+kind)
        results[kind] = dict(draws=draws, changed=changes, empty=empty, faces=faces, removed=removed)
    return results


def differential(text):
    totals = counters(text, 'proof')
    samples = PAIR.findall(text)
    require(len(samples) == text.count('GeometryProof '), 'missing readback')
    for kind, *values in samples:
        width, height, kept, painted, colour, depth = map(int, values)
        require(width and height and kept and painted <= width*height*16, 'invalid sample')
        require(colour == depth == 0, 'readback differs for '+kind)
        totals[kind].setdefault('painted', []).append(painted)
    for kind, data in totals.items():
        require(any(data.get('painted', [])), 'no contributing draw for '+kind)
    return totals
