#!/usr/bin/env python3
"""A run of obng-profile-anvil-harbour-sweep.txt in one line: the frames each sweep drew against the beats it
lasted (from the marks' scene calls in OBVR.log), and the scene pass inside each sweep (from the capture).

  tools/sweep-beats.py <run folder> [label] [--hz 90]"""
import csv, glob, re, statistics, sys

d = sys.argv[1].rstrip('/')
label = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith('--') else ''
hz = float(sys.argv[sys.argv.index('--hz') + 1]) if '--hz' in sys.argv else 90.0
t = open(d + '/OBVR.log', errors='replace').read()
m = {a: (float(b), int(c), int(e)) for a, b, c, e in
     re.findall(r'HandScript: mark (\S+) \(t=([\d.]+) s, line \d+, scene call (\d+), tick (\d+)', t)}
caps = [c for c in sorted(glob.glob(d + '/OBVR-performance-*')) if not c.endswith('report')]
ms = []
if caps:
    ms = sorted((int(r['start_tick']), (int(r['end_tick']) - int(r['start_tick'])) / 1e4)
                for r in csv.DictReader(open(caps[0] + '/cpu_events.csv', newline='')) if r['event_type'] == 'scene_pass')
out = [label, 'stand %.1f fps' % ((m['stood'][1] - m['stand'][1]) / (m['stood'][0] - m['stand'][0]))]
for s in ('sweep-1', 'sweep-2', 'sweep-3'):
    dt = m[s + '-end'][0] - m[s][0]
    n = m[s + '-end'][1] - m[s][1]
    want = round(dt * hz)
    w = [x for st, x in ms if m[s][2] <= st < m[s + '-end'][2]]
    extra = ', scene median %.1f max %.1f, over 8 ms %d' % (statistics.median(w), max(w), sum(x > 8 for x in w)) if w else ''
    out.append('%s: %d of %d beats missed%s' % (s, want - n, want, extra))
print(' | '.join(out))
