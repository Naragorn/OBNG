"""Resolve TREE winners against the same plugin and archive order as terrain."""
from dataclasses import dataclass
import hashlib
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'landscape'))
from generate import plugin_inputs, stamp
from materials import archive, asset
from records import collect, fields, name, payload, require

PREFIX = 'Textures/Trees/Billboards/'


def safe(path):
    parts = path.split('/')
    require(all(p and p not in ('.', '..') and p == p.strip() and not p.endswith('.') and
                all(32 <= ord(c) < 127 and c not in ':*?"<>|\\' for c in p) for p in parts),
            f'unsafe tree asset path {path!r}')
    return path


@dataclass(frozen=True)
class Tree:
    form: int
    model: str
    icon: str
    width: float
    height: float
    seed: int
    settings: bytes

    @property
    def output(self):
        return PREFIX + self.model[:-4]+'.dds'

    def large(self):
        return not (0 < self.width <= 200 or 0 < self.height <= 350)

    def key(self, index):
        h = hashlib.sha256(f'OTG1/{self.form}/{self.seed}/{self.model}'.encode())
        h.update(self.settings)
        h.update(asset(index, 'trees/'+self.model))
        return h.hexdigest()

    def request(self, key):
        model = self.model.replace('/', '\\')
        return f'{self.form:08x} {self.seed} {key} \\{model}\n'


def parse(form, raw):
    data = dict(fields(raw))
    if not data.get(b'MODL', b'').rstrip(b'\0'):
        return None
    path = name(data[b'MODL'])
    require(path.startswith('\\') and path.endswith('.spt') and path.count('.') == 1 and len(path) <= 228,
            f'unsupported TREE model {path!r}')
    model = safe(path[1:].replace('\\', '/'))
    icon = name(data[b'ICON']).replace('\\', '/').lstrip('/') if b'ICON' in data else ''
    size = data.get(b'BNAM', bytes(8))
    seeds = data.get(b'SNAM', b'')
    require(len(size) == 8 and len(seeds) % 4 == 0, 'bad TREE size or seed list')
    w, h = struct.unpack('<ff', size)
    require(math.isfinite(w) and math.isfinite(h), 'nonfinite TREE size')
    seed = next((v for v, in struct.iter_unpack('<I', seeds) if v), 1)
    return Tree(form, model, icon, w, h, seed, data.get(b'CNAM', b''))


class Winners(dict):
    def add(self, slots, tag, form, world, cell, flags, raw):
        if flags & 0x20:
            self.pop(form, None)
        else:
            self[form] = payload(raw, flags)


def select(winners, index):
    todo = {}
    counts = dict(records=len(winners), existing=0, small=0, empty=0)
    for form, raw in winners.items():
        tree = parse(form, raw)
        if tree is None:
            counts['empty'] += 1
            continue
        if tree.output.lower() in index:
            counts['existing'] += 1
        elif not tree.large():
            counts['small'] += 1
        else:
            other = todo.setdefault(tree.output, tree)
            require((tree.icon, tree.settings, tree.height, tree.seed) ==
                    (other.icon, other.settings, other.height, other.seed),
                    f'incompatible TREE records share {tree.output}')
    return todo, counts


def loose_files(folder, suffix, ancestors=()):
    # Mod managers may link a whole leaf or billboard directory.
    resolved = folder.resolve(strict=True)
    require(resolved not in ancestors and len(ancestors) < 64, f'recursive tree folder {folder}')
    for path in folder.iterdir():
        if path.is_dir():
            yield from loose_files(path, suffix, (*ancestors, resolved))
        elif path.suffix.lower() == suffix:
            require(path.is_file(), f'broken tree asset {path}')
            yield path


def sources(args):
    plugins, archives = plugin_inputs(args)
    loose = {}
    roots = []
    for folder in args.data.iterdir():
        if folder.name.lower() == 'trees':
            roots.append((folder, '.spt'))
        if folder.name.lower() == 'textures':
            roots.extend((p, '.dds') for p in folder.iterdir() if p.name.lower() == 'trees')
    for folder, suffix in roots:
        for path in loose_files(folder, suffix):
            key = path.relative_to(args.data).as_posix().lower()
            require(key not in loose, f'ambiguous tree asset {key}')
            loose[key] = (path, None)
    return plugins, archives, loose


def signature(paths):
    plugins, archives, loose = paths
    return [[stamp(p) for p in plugins], [stamp(p) for p in archives],
            [[k, stamp(p)] for k, (p, _) in sorted(loose.items())]]


def inventory(paths):
    plugins, archives, loose = paths
    index = {}
    for path in archives:
        with path.open('rb') as stream:
            for e in archive.entries(stream):
                if e.name.startswith(('textures/trees/', 'trees/')):
                    index[e.name] = (path, e)
    index.update(loose)
    winners = collect(plugins, Winners(), groups=(b'TREE',), tags=(b'TREE',))
    todo, counts = select(winners, index)
    return todo, counts, index
