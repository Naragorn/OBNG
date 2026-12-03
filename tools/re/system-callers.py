#!/usr/bin/env python3
"""An OBVR profiler capture's samples inside the system's libraries (ntdll, KERNEL32, KERNELBASE, ucrtbase, win32u)
by the engine function that called: the first stack word that lies in Oblivion.exe, named from re/symbols. The
sampler's stack words can be stale (knowledge/actor-frame-map.md) - a hint to read the code by, not a proof.

  system-callers.py <capture folder> [--top 16]"""
import bisect, collections, csv, os, sys

cap = sys.argv[1]
top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 16
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
page = {int(r['page'], 16): r['module'] for r in csv.DictReader(open(cap + '/samples-modules.csv'))}
system = {'ntdll.dll', 'kernel32.dll', 'kernelbase.dll', 'ucrtbase.dll', 'win32u.dll'}
names = {}
for row in csv.reader(open(os.path.join(root, 're/symbols/tes4decomp.csv'), errors='replace')):
    if len(row) > 1 and row[0].startswith('0x'):
        try:
            names[int(row[0], 16)] = row[1]
        except ValueError:
            pass
starts = sorted(int(x[:-2], 16) for x in os.listdir(os.path.join(root, 're/export/rea-all/functions')) if x.endswith('.c'))


def module(a):
    return page.get(a >> 16, '?')


def name(a):
    s = starts[bisect.bisect_right(starts, a) - 1]
    return '%08X %s+%X' % (s, names.get(s, '?'), a - s)


rows = list(csv.DictReader(open(cap + '/samples.csv')))
scene = [int(r['end_tick']) - int(r['start_tick']) for r in csv.DictReader(open(cap + '/cpu_events.csv')) if r['event_type'] == 'scene_pass']
per = sum(scene) / len(scene) / 1e4 / sum(r['in_pass'] == '1' for r in rows)
for want, label in (('1', 'inside the scene pass'), ('0', 'outside it')):
    by, pairs, total, none = collections.Counter(), collections.Counter(), 0, 0
    for r in rows:
        if r['in_pass'] != want or module(int(r['eip'], 16)).lower() not in system:
            continue
        total += 1
        engine = [int(r[k], 16) for k in ('w0', 'w1', 'w2', 'w3', 'w4', 'w5', 'w6', 'w7') if r[k] and module(int(r[k], 16)) == 'Oblivion.exe']
        if not engine:
            none += 1
            continue
        by[engine[0]] += 1
        if len(engine) > 1:
            pairs[(engine[0], engine[1])] += 1
    print('%s: %.2f ms a frame in the system libraries, %.2f ms of it with no engine address on the stack (waits, other callers)'
          % (label, total * per, none * per))
    for a, c in by.most_common(top):
        print('  %.3f ms  %s' % (c * per, name(a)))
    print('  by caller pair:')
    for (a, b), c in pairs.most_common(top):
        print('  %.3f ms  %s  <-  %s' % (c * per, name(a), name(b)))
