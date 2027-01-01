#!/usr/bin/env python3
"""How much indexed vegetation work is concentrated in the largest draws?"""
import argparse
from collections import defaultdict
import csv
import json
from statistics import fmean
import sys

import bench_frames as metrics
from bench_frames import require
from fragment_report import collect, records, PASSES
from merge_xr import ROOT
from paired_checks import native_script
from paired_plan import WINDOWS
from paired_report import report, NS


def concentration(rows, count):
    require(count > 0 and rows and min(rows) >= 0, 'invalid ranking')
    return sum(sorted(rows, reverse=True)[:count])


def summarize(rows, ids):
    work = defaultdict(list)

    def visit():
        for row in rows:
            frame, primitives, fragments, tag, state, sample, mode = row
            if frame in ids and not mode:
                work[tag, bool(state & 8), frame].append(fragments)
            yield row

    live, draws, _, _, _ = collect(visit(), ids)
    require(ids and all(draws[i,t] for i in ids for t in PASSES), 'missing vegetation')
    for tag in PASSES:
        for blend in (False, True):
            series = [work[tag,blend,i] for i in sorted(ids)]
            if not any(series):
                continue
            totals = [sum(row) for row in series]
            top = [concentration(row,10) if row else 0 for row in series]
            heavy = [sum(n for n in row if n >= 2_000_000) for row in series]
            share = lambda counts: f'{100*sum(counts)/sum(totals):.3f}' if sum(totals) else ''
            yield [tag, int(blend), len(series), f'{fmean(map(len,series)):.2f}',
                   f'{fmean(totals):.1f}', max(totals), share(top), share(heavy)]
        require(all(live[i,tag] == sum(work[tag,False,i])+sum(work[tag,True,i]) for i in ids),
                'unreconciled fragment trace')


def analyze(name):
    run = ROOT/'runs'/name
    require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs', 'invalid path')
    meta = json.loads((run/'meta.json').read_text())
    require(meta['engine'] == 'native' and meta['profile'] and meta.get('fragment_probe'), 'probe required')
    result = report(run, fragments=True)
    folder = run/'bin'
    start, _ = native_script((folder/'Harness.log').read_text(errors='replace'))
    _, presents, _ = metrics.read_profiles(folder)
    for window, (a, b) in WINDOWS.items():
        ids = {row[1] for row in metrics.window(presents,start+a*NS,start+b*NS)[1:]}
        with (folder/'fragments.bin').open('rb') as stream:
            for row in summarize(records(stream), ids):
                yield [name,'xr' if result['vr'] else 'desktop',window,*row]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    require(len(set(args.names)) == len(args.names), 'duplicate runs')
    rows = [row for name in args.names for row in analyze(name)]
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow('run mode window pass blend frames draws_mean invocations_mean invocations_worst top10_pct above_2m_pct'.split())
    out.writerows(rows)
