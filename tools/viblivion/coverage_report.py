#!/usr/bin/env python3
"""Measure precise sample coverage lost to the final alpha test at fixed depth."""
import argparse
from collections import defaultdict
import csv
import json
from struct import Struct
import sys

from bench_frames import require, trace, window
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import report, NS

ROW = Struct('<QQQQIIIIIIiI')
CAPACITY = 32768


def records(data):
    require(len(data) == ROW.size*CAPACITY, 'truncated sample count trace')
    count, *rest = ROW.unpack_from(data)
    require(0 < count < CAPACITY and not any(rest), 'invalid sample count header')
    return ROW.iter_unpack(memoryview(data)[ROW.size:(count+1)*ROW.size])


def triplets(rows):
    controls = {}
    for frame, shader, passed, invocations, tag, serial, mode, state, n, first, base, key in rows:
        require(frame and shader and serial and n and tag in (14,405) and mode in (0,1,2), 'bad sample identity')
        require((state & 133) == 5 and (state >> 8 & 15) in (5,7) and key == int(mode != 1),
                'invalid alpha or depth control')
        identity = (frame, tag, state, shader, n, first, base)
        saved, result = controls.setdefault(serial, (identity, {}))
        require(identity == saved and mode not in result, 'mismatched or repeated control')
        result[mode] = (passed, invocations)
    require(controls and sorted(controls) == list(range(1, len(controls)+1)), 'serial gap')
    for (frame, tag, state, *_), result in controls.values():
        require(len(result) == 3 and result[2] == (0,0), 'incomplete replay or failed NEVER control')
        (live, calls), (no_alpha, before) = result[0], result[1]
        require(live <= no_alpha, 'more samples with alpha test')
        yield frame, tag, int(bool(state & 8)), live, no_alpha, calls, before


def totals(selected):
    require(selected, 'missing replay data')
    passed, before, calls, raw_calls = [sum(v[i] for v in selected) for i in range(4)]
    return [len(selected), sum(v[1] > 0 for v in selected), passed, before,
            round(100*(1-passed/before),3) if before else '', calls, raw_calls]


def validate_samples(window_name, selected):
    # A sampled draw can be entirely occluded even with alpha disabled.
    # Preserve the zero control without assigning it a rejection ratio.
    covered = totals(selected)[1]
    require(window_name == 'market' or covered > 0, 'no covered draws on the road')


def analyze(run, meta):
    require(meta.get('coverage') is True, 'not a coverage launch')
    report(run, coverage=True)
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    presents = trace(folder/'present.bin')
    rows = list(triplets(records((folder/'coverage.bin').read_bytes())))
    for name, (a, b) in WINDOWS.items():
        ids = {row[1] for row in window(presents, start+a*NS, start+b*NS)[1:]}
        groups = defaultdict(list)
        for frame, tag, blended, *counts in rows:
            if frame in ids:
                groups[tag, 'all'].append(counts)
                groups[tag, str(blended)].append(counts)
        for tag in (14,405):
            validate_samples(name, groups[tag, 'all'])
        for (tag, blend), samples in sorted(groups.items()):
            yield [run.name, 'xr' if meta['vr'] else 'desktop', name, tag, blend, *totals(samples)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs=2)
    modes, rows, shared, runs = set(), [], {}, []
    for name in parser.parse_args().names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
        meta = json.loads((run/'meta.json').read_text())
        modes.add(meta['vr'])
        runs.append((meta['started'], meta['finished']))
        for key in ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner'):
            require(shared.setdefault(key, meta[key]) == meta[key], key+' drift')
        rows.extend(analyze(run, meta))
    (a,b), (c,d) = sorted(runs)
    require(modes == {True, False} and a < b < c < d, 'missing mode or overlap')
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(('run,mode,window,pass,blend,pairs,covered,passed,without_alpha,'
                  'rejected_pct,live_invocations,without_alpha_invocations').split(','))
    out.writerows(rows)


if __name__ == '__main__':
    main()
