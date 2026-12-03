#!/usr/bin/env python3
"""An OBVR profiler capture's samples inside OBNG.dll named by function when the DLL that ran has no map (a build
of the Windows session): each sample's code bytes are looked up in a build that has one (the same source, the same
compiler - the bytes around an instruction match where no address is embedded), and the function is read from
that build's map. Samples whose bytes are found nowhere, or in several functions, are counted as such.

  name-foreign-build.py <capture folder> <the DLL that ran> <a DLL with a map> <its map> [--top 30]"""
import bisect, collections, csv, re, struct, sys

cap, ran_path, ref_path, map_path = sys.argv[1:5]
top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 30


def text_of(path):
    b = open(path, 'rb').read()
    pe = struct.unpack_from('<I', b, 0x3C)[0]
    count = struct.unpack_from('<H', b, pe + 6)[0]
    table = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
    for i in range(count):
        s = table + 40 * i
        if b[s:s + 5] == b'.text':
            size, rva, _, raw = struct.unpack_from('<IIII', b, s + 8)
            return rva, b[raw:raw + size]
    raise SystemExit(path + ': no .text')


ran_rva, ran = text_of(ran_path)
ref_rva, ref = text_of(ref_path)
starts, names = [], []
for line in open(map_path, errors='replace'):
    m = re.match(r'\s*0001:([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{16})', line)
    if m:
        starts.append(int(m.group(1), 16) + ref_rva)
        names.append(m.group(2))
order = sorted(range(len(starts)), key=starts.__getitem__)
starts = [starts[i] for i in order]
names = [names[i] for i in order]


def function_at(rva):
    i = bisect.bisect_right(starts, rva) - 1
    return names[i] if i >= 0 else '?'


def short(name):
    m = re.match(r'\?+([^@]+)@(?:\?\$)?([^@]+)@', name)
    if name.startswith('??$') or name.startswith('?$'):
        return name[:70]
    return (m.group(2) + '::' + m.group(1)) if m else name[:70]


def lookup(rva):
    """The function in the reference build whose code holds the bytes around rva of the build that ran."""
    at = rva - ran_rva
    for before, after in ((12, 12), (4, 14), (14, 4), (2, 9), (9, 2), (0, 7)):
        if at - before < 0:
            continue
        needle = ran[at - before:at + after]
        found = set()
        pos = ref.find(needle)
        while pos >= 0 and len(found) < 3:
            found.add(function_at(pos + before + ref_rva))
            pos = ref.find(needle, pos + 1)
        if len(found) == 1:
            return found.pop()
    return None


base = None
for r in csv.DictReader(open(cap + '/samples-modules.csv')):
    if r['module'].lower() == 'obng.dll':
        base = int(r['base'], 16)
if base is None:
    raise SystemExit('no OBNG.dll in the capture')
rows = list(csv.DictReader(open(cap + '/samples.csv')))
scene = [(int(r['end_tick']) - int(r['start_tick'])) for r in csv.DictReader(open(cap + '/cpu_events.csv')) if r['event_type'] == 'scene_pass']
pass_ms = sum(scene) / len(scene) / 1e4
inside = sum(r['in_pass'] == '1' for r in rows)
cache = {}
for want, label in (('1', 'inside the scene pass'), ('0', 'outside it')):
    by = collections.Counter()
    for r in rows:
        e = int(r['eip'], 16) - base
        if r['in_pass'] != want or not ran_rva <= e < ran_rva + len(ran):
            continue
        if e not in cache:
            cache[e] = lookup(e)
        by[cache[e] or '(bytes not found in the reference build)'] += 1
    total = sum(by.values())
    per = pass_ms / inside  # ms a frame one sample stands for, from the pass's samples
    print('%s: %d samples in OBNG.dll, %.2f ms a frame' % (label, total, total * per))
    for name, n in by.most_common(top):
        print('  %5.1f %%  %.3f ms  %s' % (100.0 * n / total, n * per, short(name)))
