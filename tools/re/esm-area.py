#!/usr/bin/env python3
"""The references of a worldspace inside a rectangle, over a whole load order: every placed object with its base's
type, editor id and model, its position, heading and scale, the last plugin that places or moves it, and for a door
whether it leads into another cell. A reference a later plugin deletes or moves out is dropped; persistent ones (doors)
are found by their position, whatever cell group holds them. For laying a route over a town's buildings.

Usage: esm-area.py <Data folder> <Plugins.txt> <worldspace editor id> <x0> <y0> <x1> <y1> [--types STAT,DOOR]
       [--model REGEX] [--json FILE] [--without "A.esp;B.esp"]
As a module: load_order(data, plugins_txt, without), area(data, order, world, rect) -> [reference dict]."""
import json, os, re, struct, sys, zlib

BASES = {b'STAT', b'DOOR', b'ACTI', b'CONT', b'FURN', b'LIGH', b'TREE', b'FLOR', b'MISC', b'NPC_', b'CREA'}


def subs(body):
    """(tag, bytes) of a record's subrecords; XXXX gives the next one's real size."""
    p, big = 0, None
    while p + 6 <= len(body):
        tag, size = body[p:p + 4], struct.unpack_from('<H', body, p + 4)[0]
        if tag == b'XXXX':
            big = struct.unpack_from('<I', body, p + 6)[0]
            p += 6 + size
            continue
        size = big if big is not None else size
        big = None
        yield tag, body[p + 6:p + 6 + size]
        p += 6 + size


def body_of(data, p):
    """A record's subrecord bytes (unpacked when the record is compressed), its flags and its form id."""
    size, flags, form = struct.unpack_from('<III', data, p + 4)
    raw = data[p + 20:p + 20 + size]
    if flags & 0x00040000:
        raw = zlib.decompress(raw[4:])
    return raw, flags, form


def load_order(data_dir, plugins_txt, without=()):
    """The active plugins in the game's order: masters (.esm) first, each group in Plugins.txt's order."""
    names = [l.strip() for l in open(plugins_txt, errors='ignore') if l.strip() and not l.startswith('#')]
    names = [n for n in names if n.lower() not in {w.lower() for w in without}]
    have = {f.lower(): f for f in os.listdir(data_dir)}
    names = ['Oblivion.esm'] + [n for n in names if n.lower() != 'oblivion.esm']
    names = [have[n.lower()] for n in names if n.lower() in have]
    return [n for n in names if n.lower().endswith('.esm')] + [n for n in names if not n.lower().endswith('.esm')]


class Plugin:
    def __init__(self, data_dir, name):
        self.name, self.data = name, open(os.path.join(data_dir, name), 'rb').read()
        head, _, _ = body_of(self.data, 0)
        self.masters = [v.rstrip(b'\0').decode('latin-1') for t, v in subs(head) if t == b'MAST']

    def key(self, form):
        """A form id of this file as (the plugin that owns the form, its low three bytes)."""
        index = form >> 24
        owner = self.masters[index] if index < len(self.masters) else self.name
        return owner.lower(), form & 0xFFFFFF

    def top_groups(self):
        p = 20 + struct.unpack_from('<I', self.data, 4)[0]
        while p < len(self.data):
            size = struct.unpack_from('<I', self.data, p + 4)[0]
            yield self.data[p + 8:p + 12], p, p + size
            p += size


def read_bases(plugin, bases):
    """The placeable base objects of a plugin into bases: key -> (type, editor id, model)."""
    for label, start, end in plugin.top_groups():
        if label not in BASES:
            continue
        p = start + 20
        while p < end:
            body, _, form = body_of(plugin.data, p)
            fields = dict((t, v) for t, v in subs(body) if t in (b'EDID', b'MODL'))
            bases[plugin.key(form)] = (label.decode(), fields.get(b'EDID', b'').rstrip(b'\0').decode('latin-1'),
                                       fields.get(b'MODL', b'').rstrip(b'\0').decode('latin-1'))
            p += 20 + struct.unpack_from('<I', plugin.data, p + 4)[0]


def world_children(plugin, world):
    """(start, end) of the group holding the worldspace's cells in this plugin, or None. A WRLD record is followed
    by the group of its children; an override carries the editor id like the master's record."""
    for label, start, end in plugin.top_groups():
        if label != b'WRLD':
            continue
        p, found = start + 20, False
        while p < end:
            tag, size = plugin.data[p:p + 4], struct.unpack_from('<I', plugin.data, p + 4)[0]
            if tag == b'GRUP':
                if found:
                    return p + 20, p + size
                p += size
                continue
            body, _, _ = body_of(plugin.data, p)
            edid = next((v.rstrip(b'\0').decode('latin-1') for t, v in subs(body) if t == b'EDID'), '')
            found = edid.lower() == world.lower()
            p += 20 + size
    return None


def read_refs(plugin, span, refs):
    """Every REFR, ACHR and ACRE under the span into refs: key -> reference dict (a later plugin's replaces)."""
    p, end = span
    while p < end:
        tag, size = plugin.data[p:p + 4], struct.unpack_from('<I', plugin.data, p + 4)[0]
        if tag == b'GRUP':
            read_refs(plugin, (p + 20, p + size), refs)
            p += size
            continue
        if tag in (b'REFR', b'ACHR', b'ACRE'):
            body, flags, form = body_of(plugin.data, p)
            ref = {'plugin': plugin.name, 'deleted': bool(flags & 0x20), 'disabled': bool(flags & 0x800), 'scale': 1.0,
                   'teleports': False, 'parent': None, 'form': f'{form & 0xFFFFFF:06X}'}
            for t, v in subs(body):
                if t == b'NAME':
                    ref['base'] = plugin.key(struct.unpack_from('<I', v)[0])
                elif t == b'DATA' and len(v) >= 24:
                    x, y, z, _, _, rz = struct.unpack_from('<6f', v)
                    ref.update(x=x, y=y, z=z, heading=rz * 57.29578 % 360.0)
                elif t == b'XSCL':
                    ref['scale'] = struct.unpack_from('<f', v)[0]
                elif t == b'XTEL':
                    ref['teleports'] = True
                elif t == b'XESP':  # the enable parent: the reference follows its state, or the opposite of it
                    ref['parent'] = (plugin.key(struct.unpack_from('<I', v)[0]), bool(v[4] & 1))
            refs[plugin.key(form)] = ref
        p += 20 + size


def area(data_dir, order, world, rect):
    """The live references of the worldspace inside rect (x0, y0, x1, y1), with their bases named."""
    bases, refs = {}, {}
    for name in order:
        plugin = Plugin(data_dir, name)
        read_bases(plugin, bases)
        span = world_children(plugin, world)
        if span:
            read_refs(plugin, span, refs)
    out = []
    for ref in refs.values():
        if ref['deleted'] or 'x' not in ref or 'base' not in ref:
            continue
        if not (rect[0] <= ref['x'] < rect[2] and rect[1] <= ref['y'] < rect[3]):
            continue
        kind, edid, model = bases.get(ref['base'], ('?', '', ''))
        out.append(dict(ref, type=kind, base_id=edid, model=model, base=None))
    return out


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    data_dir, plugins_txt, world = sys.argv[1:4]
    rect = [float(v) for v in sys.argv[4:8]]
    order = load_order(data_dir, plugins_txt, [w for w in opt('--without', '').split(';') if w])
    found = area(data_dir, order, world, rect)
    types = set(opt('--types', '').split(',')) - {''}
    model = re.compile(opt('--model', ''), re.I)
    found = [r for r in found if (not types or r['type'] in types) and model.search(r['model'])]
    if '--json' in sys.argv:
        json.dump(found, open(opt('--json', ''), 'w'), indent=1)
    for r in sorted(found, key=lambda r: (r['type'], r['model'], r['x'])):
        print(f"{r['type']} {r['x']:9.0f} {r['y']:9.0f} {r['z']:7.0f} h{r['heading']:5.0f} x{r['scale']:.2f} "
              f"{'door-in ' if r['teleports'] else ''}{'off ' if r['disabled'] else ''}{r['base_id']} {r['model']} [{r['plugin']}]")
    print(f'{len(found)} references in {len(order)} plugins')


if __name__ == '__main__':
    main()
