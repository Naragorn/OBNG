#!/usr/bin/env python3
"""Reads [Probe] HitchWatch's lines of a run's OBNG.log: each long step between two marks with its samples, the code
addresses named (re/symbols/tes4decomp.csv by rea-all's function starts).
Usage: hitches.py <run folder> [--from flight] [--to leg-5] [--min-ms 30] [--depth 7] [--summary]
A mark the run does not have stands for the run's first (--from) or last (--to) mark. tools/release/measure.sh
turns the watch on for every VR run with OBNG and prints this reader's first line."""
import bisect, collections, glob, os, re, sys
run = sys.argv[1]
def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
starts = sorted(int(os.path.basename(p)[:-2], 16) for p in glob.glob('re/export/rea-all/functions/0x*.c'))
sym = {}
for line in open('re/symbols/tes4decomp.csv', errors='ignore'):
    p = line.strip().split(',')
    try: sym[int(p[0], 16)] = p[1]
    except ValueError: pass
def name(word):
    if re.fullmatch(r'[0-9A-F]{8}', word):
        ip = int(word, 16); i = bisect.bisect_right(starts, ip) - 1
        return sym.get(starts[i]) or f'{starts[i]:#x}'
    return word.split('+')[0]
marks = {m: int(t) for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(run + '/OBVR.log', errors='ignore').read())}
lo, hi = marks.get(opt('--from', 'flight'), min(marks.values())), marks.get(opt('--to', 'leg-5'), max(marks.values()))
minms, depth = float(opt('--min-ms', '30')), int(opt('--depth', '7'))
hitches, cur = [], None
for line in open(run + '/OBNG.log', errors='ignore'):
    m = re.search(r'hitch watch - step (\d+) took ([\d.]+) ms \(began at tick (\d+)\)', line)
    if m:
        cur = {'ms': float(m.group(2)), 'tick': int(m.group(3)), 'samples': []}
        hitches.append(cur); continue
    m = re.search(r'hitch watch -   \+([\d.]+) ms at (\S+) <-(.*)', line)
    if m and cur is not None:
        rest = m.group(3).split(' | ')
        cur['samples'].append((float(m.group(1)), m.group(2), rest[0].split(), rest[1:]))
def pose(s):  # the headset's pose wait: OBVR on top of the stack, the thread asleep
    return 'OBVR.dll' in [w.split('+')[0] for w in s[2][:4]] or s[1].startswith('OBVR.dll')
total = collections.Counter(); n = 0
for h in hitches:
    if not (lo <= h['tick'] <= hi) or h['ms'] < minms: continue
    n += 1
    work = [s for s in h['samples'] if not pose(s)]
    if '--summary' not in sys.argv:
        print(f"\n+{(h['tick'] - lo) / 1e7:5.1f} s  step {h['ms']:6.1f} ms, {len(work)} samples at work, {len(h['samples']) - len(work)} in the pose wait")
    last = None
    for ms, eip, words, locks in work:
        chain = [name(eip)]
        for w in words:
            nm = name(w)
            if nm != chain[-1]: chain.append(nm)
        key = ' < '.join(chain[:depth]) + (('  [' + '; '.join(locks) + ']') if locks else '')
        total[' < '.join(chain[:4])] += 1
        if '--summary' not in sys.argv and key != last:
            print(f'   +{ms:5.1f}  {key}')
        last = key
longest = max((h['ms'] for h in hitches if lo <= h['tick'] <= hi), default=0.0)
print(f'\n== {n} steps of {minms} ms or more between the marks (longest written {longest:.1f} ms); samples at work by place')
for k, v in total.most_common(40): print(f'  {v:4d}  {k}')
