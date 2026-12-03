#!/usr/bin/env python3
"""A run's [Timed] spike lines by the scenario's marks: for each span between two marks the spikes in it and, per
timed function, its calls and time a spike (median and largest) - what the long frames of a phase have that the
long frames of another have not.

  spike-phases.py <run folder> [--from MARK --to MARK ...]   (default: every pair of consecutive marks)"""
import re, statistics, sys

d = sys.argv[1].rstrip('/')
marks = [(a, int(t)) for a, t in re.findall(r'HandScript: mark (\S+) \(t=[\d.]+ s, line \d+, scene call \d+, tick (\d+)',
                                             open(d + '/OBVR.log', errors='replace').read())]
spikes = []
for line in open(d + '/OBNG.log', errors='replace'):
    m = re.search(r'Timed spike: (\S+) ([\d.]+) ms ending at tick (\d+) - (.*)', line)
    if m:
        parts = {n: (float(ms), int(c)) for n, ms, c in re.findall(r'(\S+) ([\d.]+) ms \((\d+) calls?', m.group(4))}
        spikes.append((int(m.group(3)), float(m.group(2)), parts))
names = sorted({n for _, _, p in spikes for n in p})
for (a, ta), (b, tb) in zip(marks, marks[1:]):
    inside = [s for s in spikes if ta <= s[0] < tb]
    if not inside:
        print('%s .. %s: no spike' % (a, b))
        continue
    print('%s .. %s (%.1f s): %d spikes, the watched call median %.1f ms, largest %.1f, sum %.0f ms'
          % (a, b, (tb - ta) / 1e7, len(inside), statistics.median(s[1] for s in inside), max(s[1] for s in inside), sum(s[1] for s in inside)))
    for n in names:
        calls = [s[2].get(n, (0.0, 0))[1] for s in inside]
        ms = [s[2].get(n, (0.0, 0))[0] for s in inside]
        print('    %-28s calls median %5d largest %5d sum %6d | ms median %.3f largest %.3f sum %.2f'
              % (n, statistics.median(calls), max(calls), sum(calls), statistics.median(ms), max(ms), sum(ms)))
