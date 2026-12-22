#!/usr/bin/env python3
"""Counts what TES4Edit's cleaning would find in the active plugins: records that are the same as their masters'
(ITM) and deleted references (UDR). Changes nothing.

Usage: count_dirty_plugins.py [DATA] [PLUGINS.TXT]     (default: the Windows game's)
A record counts as the same when it equals the original and every override of it among the plugin's own masters:
same flags, same fields byte for byte, form ids compared through both files' lists of masters. Fields that TES4Edit
sorts before it compares are not sorted here, so its number can be higher."""
import collections, mmap, os, struct, sys, zlib

DATA = sys.argv[1] if len(sys.argv) > 1 else '/run/media/nadi/Programs/Steam/steamapps/common/Oblivion/Data'
LIST = sys.argv[2] if len(sys.argv) > 2 else '/run/media/nadi/Programs/Users/Nadi/AppData/Local/Oblivion/Plugins.txt'
PLACED = {b'REFR', b'ACHR', b'ACRE'}
PARENTS = {b'CELL', b'WRLD', b'DIAL'}
DELETED, PACKED = 0x20, 0x40000


class Plugin:
    def __init__(self, path):
        self.name = os.path.basename(path)
        with open(path, 'rb') as f:
            self.data = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        size = struct.unpack_from('<I', self.data, 4)[0]
        self.masters, at = [], 20
        while at < 20 + size:
            tag, length = self.data[at:at + 4], struct.unpack_from('<H', self.data, at + 4)[0]
            if tag == b'MAST':
                self.masters.append(self.data[at + 6:at + 6 + length].rstrip(b'\0').decode('cp1252').lower())
            at += 6 + length
        self.files = self.masters + [self.name.lower()]
        self.records = {}      # (file, low id) -> offset
        self.children = set()  # low-level: raw ids with a group of children
        data, end, read = self.data, len(self.data), struct.Struct('<4sIII').unpack_from
        at = 20 + size
        while at < end:
            tag, length, a, b = read(data, at)  # a: a group's label, a record's flags
            if tag == b'GRUP':
                kind = struct.unpack_from('<I', data, at + 12)[0]
                if kind in (1, 6, 7) and length > 20:
                    self.children.add(a)
                at += 20
            else:
                self.records[self.key(b)] = at
                at += 20 + length

    def key(self, form):
        index = form >> 24
        return self.files[min(index, len(self.files) - 1)], form & 0xFFFFFF

    def fields(self, at):
        size, flags = struct.unpack_from('<II', self.data, at + 4)
        body = self.data[at + 20:at + 20 + size]
        return flags & ~PACKED, zlib.decompress(body[4:]) if flags & PACKED and size > 4 else body


def same(a, at, b, bt):
    fa, ba = a.fields(at)
    fb, bb = b.fields(bt)
    if fa != fb or len(ba) != len(bb):
        return False
    if ba == bb:
        # equal bytes can still mean other files when the lists of masters differ; only the ids' top byte tells
        return True
    i, n = 0, len(ba)
    while i < n:
        if ba[i] == bb[i]:
            i += 1
            continue
        if i < 3 or ba[i - 3:i] != bb[i - 3:i] or ba[i] >= len(a.files) or bb[i] >= len(b.files) or a.files[ba[i]] != b.files[bb[i]]:
            return False
        i += 1
    return True


def main():
    present = {f.lower(): f for f in os.listdir(DATA)}
    with open(LIST, encoding='cp1252') as f:
        active = [l.strip() for l in f if l.strip() and not l.startswith('#')]
    active = [present[a.lower()] for a in active if a.lower() in present]
    plugins = {}
    for name in active:
        plugins[name.lower()] = Plugin(os.path.join(DATA, name))
    total, rows = collections.Counter(), []
    for p in plugins.values():
        itm, kinds, udr, gone, parents, missing = 0, collections.Counter(), 0, 0, 0, 0
        masters = [plugins[m] for m in p.masters if m in plugins]
        for key, at in p.records.items():
            if key[0] == p.name.lower():
                continue
            tag, _, flags, form = struct.unpack_from('<4sIII', p.data, at)
            before = [m for m in masters if key in m.records]
            if not before:
                missing += 1
                continue
            if flags & DELETED:
                if any(struct.unpack_from('<I', m.data, m.records[key] + 8)[0] & DELETED for m in before):
                    continue
                if tag in PLACED:
                    udr += 1
                else:
                    gone += 1
                continue
            if all(same(p, at, m, m.records[key]) for m in before):
                if tag in PARENTS and form in p.children:
                    parents += 1
                else:
                    itm += 1
                    kinds[tag.decode()] += 1
        rows.append((itm + udr, p.name, itm, udr, gone, parents, missing, kinds.most_common(4), len(p.records)))
        for k, v in (('itm', itm), ('udr', udr), ('gone', gone), ('parents', parents)):
            total[k] += v
    print(f'{len(plugins)} active plugins; same as the masters {total["itm"]}, deleted references {total["udr"]}, '
          f'other deleted records {total["gone"]}, cells/worlds/topics that are only there for their children {total["parents"]}')
    print(f'{sum(1 for r in rows if r[0])} plugins with something to clean')
    for r in sorted(rows, reverse=True):
        if r[0]:
            print(f'{r[2]:6} same {r[3]:5} deleted {r[4]:3} other  of {r[8]:7}  {r[1]}  {r[7]}')


main()
