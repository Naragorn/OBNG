#!/usr/bin/env python3
"""Audit same-draw A/B/A/B logs, including negative results. Never accept timings here."""
import argparse
import csv
import json
import re
import sys
from typing import NamedTuple

import bench_plan as plan
from bench_frames import require
from merge_xr import ROOT
from paired_checks import render_thread

SAMPLE = re.compile(r'EarlySample tag=(15|406) bytes=(\d+) blend=([01])')
REPEAT = re.compile(r'ReplayCheck tag=(15|406) blend=([01]) ref=(\d+) refZ=(\d+) test=(\d+) testZ=(\d+) cross=(\d+)')
DRAW = re.compile(r'AlphaProof tag=(15|406) func=(5|7) size=(\d+)x(\d+) touched=(\d+) colour=(\d+) depth=(\d+)')


class Draw(NamedTuple):
    pass_id: int
    program_bytes: int
    blend: int
    func: int
    touched: int
    colour_diff: int
    depth_diff: int
    ref_repeat: int | None
    ref_depth_repeat: int | None
    candidate_repeat: int | None
    candidate_depth_repeat: int | None
    ref_vs_candidate_repeat: int | None


def read_replays(text, size):
    pending, repeat, seen, draws = None, None, set(), []
    for line in text.splitlines():
        if 'EarlySample' in line:
            match = SAMPLE.fullmatch(line)
            require(pending is None and match, 'invalid or duplicate draw')
            pending = tuple(map(int, match.groups()))
        elif 'ReplayCheck' in line:
            match = REPEAT.fullmatch(line)
            require(pending and match and repeat is None, 'duplicate or invalid repeat')
            tag, blend, *repeat = map(int, match.groups())
            require((tag,blend) == pending[::2], 'wrong repeat')
        elif 'AlphaProof' in line:
            match = DRAW.fullmatch(line)
            require(pending and match, 'missing draw or failed replay')
            tag, func, w, h, painted, colour, depth = map(int, match.groups())
            require(tag == pending[0] and (w,h) == tuple(size) and pending[1], 'wrong target or shader')
            require(max(painted,colour,depth,*(repeat or [])) <= w*h*16, 'impossible byte count')
            key = tag, pending[2] if tag == 406 else 0
            expected = bool(colour or depth or (painted and key not in seen))
            require(expected == (repeat is not None), 'missing or unexpected repeat')
            if repeat is not None:
                seen.add(key)
            draws.append(Draw(tag-1,pending[1],pending[2],func,painted,colour,depth,*(repeat or [None]*5)))
            pending, repeat = None, None
    require(draws and pending is None, 'incomplete A/B/A/B trace')
    return draws


def mixed_proof(text, size):
    rows = read_replays(text, size)
    require(not any(any(row[5:]) for row in rows), 'replay changed colour or depth')
    visible = {(r.pass_id, r.blend) for r in rows if r.touched}
    require({(14,0), (405,0), (405,1)} <= visible, 'missing visible leaf, opaque-test or blended grass draw')
    return rows


def audit(name):
    run = ROOT/'runs'/name
    require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine'] == 'native' and not meta['profile'] and meta['exit'] == 0 and
            meta['binary'] == plan.digest(run/'bin/Oblivion'), 'invalid proof build')
    text = (run/'stdout.log').read_text(errors='replace')
    render_thread(text, 'RenderThread=1')
    require(' quit\n' in (run/'bin/Harness.log').read_text() and 'RT watchdog:' not in text, 'incomplete run')
    active = re.findall(r'^(Quad|Early|Fog|Dual|Wave)Stage (grass|leaves) ready proof=1$', text, re.M)
    kinds = {pass_id: {k for k, stage in active if stage == label} for pass_id, label in ((14,'leaves'), (405,'grass'))}
    require(all(len(s) == 1 for s in kinds.values()), 'ambiguous shader set')
    for row in read_replays(text, plan.EYE if meta['vr'] else plan.DESKTOP):
        yield [name,'xr' if meta['vr'] else 'desktop',next(iter(kinds[row.pass_id])),*row]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+')
    args = parser.parse_args()
    require(len(set(args.runs)) == len(args.runs), 'duplicate runs')
    records = [row for name in args.runs for row in audit(name)]
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(['run','mode','stage',*Draw._fields])
    writer.writerows(records)
