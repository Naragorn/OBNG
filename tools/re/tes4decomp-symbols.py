#!/usr/bin/env python3
"""Seed names for Oblivion.exe 1.2.0416 from the tes4decomp-public clone, and a
check of OBNG's and OBVR's own names against them.

tes4decomp-public (re/tes4decomp-public, a clone of
https://github.com/surdno/tes4decomp-public; AGENTS.md "Reading Oblivion.exe")
marks every reconstructed function and global with its addresses:
    // FUNCTION PC1.2.1 0x0063C730 XB1.2.1 ... PC1.2 0x0063C5F0 ...
    void HighProcess::Move(MobileObject* apRef, NiPoint3 aSideVec)
    // GLOBAL PC1.2.1 0x00B36A50 ... Name src: OR PDB
    float fSomething;
PC1.2.1 is 1.2.0416. The name source ("OR PDB" = Oblivion Remastered's PDB,
"FNV PDB", "inferred") is kept as the confidence.

Writes (both ignored by Git - derived from a repository without a licence;
regenerate with this script):
  re/symbols/tes4decomp.csv     the seed CSV (address,name,kind,confidence,
                                conflict,source) for tools/ghidra/apply-symbols.sh
  re/tes4decomp-check.md        every address re/symbols/*.csv and
                                re/functions/*.md name, against the decomp's name

Usage: tools/re/tes4decomp-symbols.py [--decomp DIR] [--root OBNG_ROOT]
       tools/re/tes4decomp-symbols.py --lookup 0x00446B90 0x006384B0 ...
         (an address inside a function is named by the function that starts
          below it in re/export/rea-all/functions, with its offset)
"""
import argparse
import bisect
import csv
import os
import re
import sys

MARK = re.compile(r'^\s*//\s*(FUNCTION|GLOBAL)\s+PC1\.2\.1\s+(0x[0-9A-Fa-f]{8})\b(.*)$')
NAME_SRC = re.compile(r'Name src:\s*([^.\n]+)')
SKIP = ('//', '#', 'template', 'static_assert')


def name_of_function(lines, i):
    """The qualified name of the definition after the marker at line i."""
    text = ''
    for j in range(i + 1, min(i + 12, len(lines))):
        s = lines[j].strip()
        if not s or s.startswith(SKIP):
            if text:
                break
            continue
        text += ' ' + s
        if '(' in text:
            break
    head = text.split('(')[0].strip()
    if not head:
        return None
    token = head.split()[-1].lstrip('*&')
    return token or None


def name_of_global(lines, i):
    for j in range(i + 1, min(i + 6, len(lines))):
        s = lines[j].strip()
        if not s or s.startswith('//'):
            continue
        s = re.split(r'[;=\[{(]', s)[0].strip()
        return s.split()[-1].lstrip('*&') if s else None
    return None


def confidence_of(lines, i, rest):
    m = NAME_SRC.search(rest)
    if m:
        return m.group(1).strip()
    for j in range(max(0, i - 3), i):
        m = NAME_SRC.search(lines[j])
        if m:
            return m.group(1).strip()
    return 'unstated'


def read_decomp(decomp):
    """address -> (name, kind, confidence, 'src/...:line'); the first marker wins."""
    found = {}
    duplicates = 0
    src = os.path.join(decomp, 'src')
    for base, _, files in os.walk(src):
        for f in files:
            if not f.endswith(('.cpp', '.h', '.inl', '.c')):
                continue
            path = os.path.join(base, f)
            with open(path, encoding='utf-8', errors='replace') as fh:
                lines = fh.read().split('\n')
            rel = os.path.relpath(path, decomp).replace(os.sep, '/')
            for i, line in enumerate(lines):
                m = MARK.match(line)
                if not m:
                    continue
                kind, addr, rest = m.group(1), int(m.group(2), 16), m.group(3)
                name = name_of_function(lines, i) if kind == 'FUNCTION' else name_of_global(lines, i)
                if not name:
                    continue
                if addr in found:
                    duplicates += 1
                    continue
                found[addr] = (name, 'function' if kind == 'FUNCTION' else 'global',
                               confidence_of(lines, i, rest), f'{rel}:{i + 2}')
    return found, duplicates


def rea_starts(root):
    d = os.path.join(root, 're', 'export', 'rea-all', 'functions')
    if not os.path.isdir(d):
        return []
    return sorted(int(f[2:-2], 16) for f in os.listdir(d) if f.startswith('0x') and f.endswith('.c'))


def lookup(addr, found, starts):
    if addr in found:
        return found[addr][0], 0
    k = bisect.bisect_right(starts, addr) - 1
    if k >= 0 and starts[k] in found and found[starts[k]][1] == 'function':
        return found[starts[k]][0], addr - starts[k]
    return None, 0


def bare(name):
    """The last part of a name, lower case, for comparing proposals."""
    return re.split(r'::|\.', name.strip().strip('`'))[-1].lower()


def check_rows(root, found):
    rows = []
    sym = os.path.join(root, 're', 'symbols')
    for f in sorted(os.listdir(sym)):
        if not f.endswith('.csv') or f == 'tes4decomp.csv':
            continue
        with open(os.path.join(sym, f), encoding='utf-8', errors='replace') as fh:
            for r in csv.DictReader(fh):
                try:
                    a = int(r.get('address', ''), 16)
                except ValueError:
                    continue
                if a in found and found[a][1] == 'function':
                    rows.append((a, r.get('name', ''), f, found[a]))
    fdir = os.path.join(root, 're', 'functions')
    for f in sorted(os.listdir(fdir)):
        m = re.match(r'0x([0-9A-Fa-f]{8})\.md$', f)
        if not m:
            continue
        a = int(m.group(1), 16)
        with open(os.path.join(fdir, f), encoding='utf-8', errors='replace') as fh:
            title = fh.readline()
        t = re.match(r'#\s*0x[0-9A-Fa-f]+\s*-\s*(.+?)\s*(\(.*\))?\s*$', title)
        if t and a in found:
            rows.append((a, t.group(1), 're/functions/' + f, found[a]))
    return rows


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(here, '..', '..')))
    ap.add_argument('--decomp')
    ap.add_argument('--lookup', nargs='*')
    a = ap.parse_args()
    decomp = a.decomp or os.path.join(a.root, 're', 'tes4decomp-public')
    if not os.path.isdir(os.path.join(decomp, 'src')):
        sys.exit(f'no tes4decomp-public clone at {decomp}')
    found, duplicates = read_decomp(decomp)
    starts = rea_starts(a.root)
    if a.lookup is not None:
        for s in a.lookup:
            addr = int(s, 16)
            name, off = lookup(addr, found, starts)
            where = found[addr - off][3] if name else ''
            print(f'0x{addr:08X}  {name or "?"}{f" +0x{off:X}" if off else ""}  {where}')
        return
    funcs = sum(1 for v in found.values() if v[1] == 'function')
    out = os.path.join(a.root, 're', 'symbols', 'tes4decomp.csv')
    with open(out, 'w', newline='', encoding='utf-8') as fh:
        w = csv.writer(fh)
        w.writerow(['address', 'name', 'kind', 'confidence', 'conflict', 'source'])
        for addr in sorted(found):
            name, kind, conf, src = found[addr]
            w.writerow([f'0x{addr:08X}', name, kind, conf, 0, 'tes4decomp-public/' + src])
    covered = sum(1 for s in starts if s in found)
    rows = check_rows(a.root, found)
    same = [r for r in rows if bare(r[1]) == bare(r[3][0])]
    differ = [r for r in rows if bare(r[1]) != bare(r[3][0])]
    rep = os.path.join(a.root, 're', 'tes4decomp-check.md')
    with open(rep, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('# OBNG\'s and OBVR\'s names against tes4decomp-public\n\n')
        fh.write('Generated by tools/re/tes4decomp-symbols.py; ignored by Git. Read: the decomp\'s markers; '
                 'a name differing here is a lead, not a verdict - OBVR\'s symbols name call sites and constants '
                 'as often as functions.\n\n')
        fh.write(f'- {funcs} functions and {len(found) - funcs} globals named for 1.2.0416 '
                 f'({duplicates} repeated markers skipped).\n')
        fh.write(f'- Of rea-all\'s {len(starts)} function starts, {covered} carry a decomp name.\n')
        fh.write(f'- Named by OBNG or OBVR at a function\'s start: {len(rows)}; the same last name {len(same)}, '
                 f'a different one {len(differ)}.\n\n')
        fh.write('| Address | OBNG / OBVR name | Where | tes4decomp-public | Its source |\n|---|---|---|---|---|\n')
        for addr, ours, where, (name, _, conf, src) in sorted(differ):
            fh.write(f'| 0x{addr:08X} | {ours.replace("|", "/")} | {where} | `{name}` ({conf}) | {src} |\n')
    print(f'{out}: {len(found)} names ({funcs} functions), {duplicates} repeated markers skipped')
    print(f'rea-all starts named: {covered} of {len(starts)}')
    print(f'{rep}: {len(rows)} of our names at a function start, {len(same)} the same, {len(differ)} different')


if __name__ == '__main__':
    main()
