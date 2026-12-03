#!/usr/bin/env python3
"""A run's capture between two marks: the scene pass, the work between two pose waits and the beats missed -
one line a run, for an A B A B of a setting that changes the frame's steady cost.

  phase-scene.py <run folder> [label] [--from stand] [--to stood] [--hz 90]"""
import csv, glob, re, statistics, sys

d = sys.argv[1].rstrip('/')
arg = lambda k, v: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else v
label = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith('--') else ''
a, b, hz = arg('--from', 'stand'), arg('--to', 'stood'), float(arg('--hz', '90'))
marks = {n: (float(t), int(c), int(k)) for n, t, c, k in
         re.findall(r'HandScript: mark (\S+) \(t=([\d.]+) s, line \d+, scene call (\d+), tick (\d+)', open(d + '/OBVR.log', errors='replace').read())}
cap = [c for c in sorted(glob.glob(d + '/OBVR-performance-*')) if not c.endswith('report')][0]
ev = [r for r in csv.DictReader(open(cap + '/cpu_events.csv', newline='')) if marks[a][2] <= int(r['start_tick']) < marks[b][2]]
scene = [(int(r['end_tick']) - int(r['start_tick'])) / 1e4 for r in ev if r['event_type'] == 'scene_pass']
waits = sorted((int(r['start_tick']), int(r['end_tick'])) for r in ev if r['event_type'] == 'poses_wait')
work = [(waits[i + 1][0] - waits[i][1]) / 1e4 for i in range(len(waits) - 1)]
want = round((marks[b][0] - marks[a][0]) * hz)
q = lambda v, p: sorted(v)[int(p * (len(v) - 1))]
print('%s | %s..%s: scene mean %.3f median %.3f p95 %.2f ms | work mean %.3f median %.3f p95 %.2f ms | %d of %d beats missed'
      % (label, a, b, statistics.mean(scene), statistics.median(scene), q(scene, .95), statistics.mean(work), statistics.median(work), q(work, .95),
         want - (marks[b][1] - marks[a][1]), want))
