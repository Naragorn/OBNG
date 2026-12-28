"""TES4 exterior cells and their winning LAND and LTEX records."""
from dataclasses import dataclass, field
import mmap
import struct
import zlib

HEADER = struct.Struct('<4s4I')
FIELD = struct.Struct('<4sH')
LIMIT = 16 << 20


def require(ok, message):
    if not ok:
        raise ValueError(message)


def fields(data):
    pos = 0
    while pos < len(data):
        require(pos + 6 <= len(data), 'short field')
        tag, size = FIELD.unpack_from(data, pos)
        pos += 6
        # Tamriel's OFST in Oblivion.esm has three consecutive XXXX markers.
        extended = None
        while tag == b'XXXX':
            require(size == 4 and pos + 10 <= len(data), 'bad extended field')
            extended, tag, size = struct.unpack_from('<I4sH', data, pos)
            pos += 10
        if extended is not None:
            size = extended
        require(pos + size <= len(data), 'field outside record')
        yield tag, data[pos:pos + size]
        pos += size


def payload(data, flags):
    if not flags & 0x40000:
        return data
    require(len(data) >= 4, 'missing compressed record length')
    n, = struct.unpack_from('<I', data)
    require(n <= LIMIT, 'oversized compressed record')
    unpack = zlib.decompressobj()
    try:
        result = unpack.decompress(data[4:], n + 1)
    except zlib.error as exc:
        raise ValueError('bad compressed record') from exc
    require(len(result) == n and unpack.eof and not unpack.unused_data, 'invalid compressed size')
    return result


def name(data):
    require(data.endswith(b'\0') and b'\0' not in data[:-1], 'bad TES4 string')
    return data[:-1].decode('cp1252').lower()


def resolve(raw, slots):
    require(raw >> 24 < len(slots) and raw & 0xffffff, f'invalid form {raw:08x}')
    return slots[raw >> 24] << 24 | (raw & 0xffffff)


def masters(header, loaded):
    slots = []
    version = False
    for tag, value in fields(header):
        if tag == b'HEDR':
            require(len(value) == 12 and not version, 'bad HEDR')
            version = True
        if tag == b'MAST':
            key = name(value)
            require(key in loaded and loaded[key] not in slots, f'missing, late or duplicate master {key}')
            slots.append(loaded[key])
    require(version, 'missing HEDR')
    return (*slots, len(loaded))


def walk(data, start, end, slots, world=None, cell=None, depth=0, *, groups=(b'WRLD', b'LTEX'),
         tags=(b'WRLD', b'CELL', b'LAND', b'LTEX')):
    require(depth <= 12, 'excessive group nesting')
    while start < end:
        require(start + 20 <= end, 'short record')
        tag, size, flags, form, _ = HEADER.unpack_from(data, start)
        body = start + 20
        start += size if tag == b'GRUP' else size + 20
        require(body <= start <= end, 'record outside parent')
        if tag == b'GRUP':
            if form == 0 and data[body-12:body-8] not in groups:
                continue
            if form in (7, 8, 10):
                continue
            child_world = resolve(flags, slots) if form == 1 else world
            child_cell = resolve(flags, slots) if form in (6, 9) else cell
            yield from walk(data, body, start, slots, child_world, child_cell, depth + 1, groups=groups, tags=tags)
        elif tag in tags and not flags & 0x1000:
            require(size <= LIMIT, 'oversized record')
            yield tag, resolve(form, slots), world, cell, flags, data[body:start]


@dataclass
class Terrain:
    worlds: dict = field(default_factory=dict)
    cells: dict = field(default_factory=dict)
    lands: dict = field(default_factory=dict)
    textures: dict = field(default_factory=lambda: {0: 'default.dds'})

    def add(self, slots, tag, form, world, cell, flags, raw):
        deleted = flags & 0x20
        if tag == b'LAND':
            require(cell is not None and world is not None, 'orphan LAND')
            if deleted:
                self.lands.pop(cell, None)
            else:
                self.lands[cell] = (world, slots, flags, raw)
            return
        table = {b'WRLD': self.worlds, b'CELL': self.cells, b'LTEX': self.textures}[tag]
        if deleted:
            table.pop(form, None)
            return
        values = {}
        for key, value in fields(payload(raw, flags)):
            if tag == b'WRLD' and key == b'OFST':
                break
            values[key] = value
        if tag == b'WRLD':
            if b'WNAM' in values or b'EDID' not in values:
                table.pop(form, None)
            else:
                table[form] = name(values[b'EDID'])
        elif tag == b'CELL' and b'XCLC' in values:
            require(world is not None and len(values[b'XCLC']) == 8, 'bad exterior CELL')
            table[form] = (world, *struct.unpack('<ii', values[b'XCLC']))
        elif tag == b'LTEX':
            table[form] = name(values.get(b'ICON', b'default.dds\0')).replace('\\', '/')

    def grid(self, world):
        require(world in self.worlds, f'missing or child world {world:08x}')
        result = {}
        for cell, (parent, slots, flags, raw) in self.lands.items():
            if parent != world or cell not in self.cells:
                continue
            owner, x, y = self.cells[cell]
            require(owner == world and (x, y) not in result, f'ambiguous LAND at {x},{y}')
            data = payload(raw, flags)
            key, mask = next(fields(data), (None, None))
            require(key == b'DATA' and len(mask) == 4, 'invalid LAND flags')
            # Paint-only LAND records have no surface. Keep the stock distant terrain there.
            if mask[0] & 1:
                result[x, y] = (slots, data)
        return result


def collect(paths, target, **selection):
    loaded = {}
    for path in paths:
        key = path.name.lower()
        require(key not in loaded and len(loaded) < 255, 'duplicate or excess plugin')
        with path.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
            require(len(data) >= 20 and data[:4] == b'TES4', f'bad header in {path.name}')
            size = HEADER.unpack_from(data)[1]
            require(size <= LIMIT and size + 20 <= len(data), 'invalid TES4 size')
            slots = masters(data[20:20+size], loaded)
            for record in walk(data, 20 + size, len(data), slots, **selection):
                try:
                    target.add(slots, *record)
                except ValueError as exc:
                    raise ValueError(f'{path.name} {record[:2]}: {exc}') from exc
            loaded[key] = len(loaded)
    return target


def read(paths):
    return collect(paths, Terrain())
