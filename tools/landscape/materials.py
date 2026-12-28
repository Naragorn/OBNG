"""Resolve diffuse DDS colours, including loose replacements, without extracting archives."""
import struct
import sys
from pathlib import Path

from records import require, resolve, fields

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'assets'))
import archive


def rgb565(v):
    return ((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)


def block_pixels(data, offset, dxt1):
    a, b, indices = struct.unpack_from('<HHI', data, offset)
    p, q = rgb565(a), rgb565(b)
    if a <= b and dxt1:
        palette = (p, q, tuple((x+y)//2 for x, y in zip(p, q)), None)
    else:
        palette = (p, q, tuple((2*x+y)//3 for x, y in zip(p, q)), tuple((x+2*y)//3 for x, y in zip(p, q)))
    return [palette[(indices >> (2*i)) & 3] for i in range(16)]


def average(data):
    require(len(data) >= 128 and data[:8] == b'DDS |\0\0\0', 'invalid DDS')
    h, w, _, depth, levels = struct.unpack_from('<5I', data, 12)
    flags, code, bits, r, g, b = struct.unpack_from('<I4s4I', data, 80)
    require(4 <= w <= 16384 and w == h and not w & (w-1) and depth <= 1 and
            levels <= w.bit_length() and not any(data[112:116]), 'unsupported DDS dimensions')
    compressed = code in (b'DXT1', b'DXT3', b'DXT5') and flags & 4
    require(compressed or (flags & 64 and bits in (24, 32) and g == 0xff00 and
                           (r, b) in ((255, 0xff0000), (0xff0000, 255))), 'unsupported DDS pixels')
    unit = (8 if code == b'DXT1' else 16) if compressed else bits//8
    pos = 128
    # Prefer the 16x16 mip. Without mips sample at most 16x16 blocks.
    while True:
        side = w//4 if compressed else w
        size = side * side * unit
        require(pos + size <= len(data), 'short DDS level')
        if w <= 16 or levels <= 1:
            break
        pos, w, levels = pos+size, w//2, levels-1
    pixels = []
    step = max(1, side//16)
    for y in range(step//2, side, step):
        for x in range(step//2, side, step):
            i = pos + (y*side+x)*unit
            if compressed:
                pixels.extend(p for p in block_pixels(data, i+unit-8, unit == 8) if p)
            else:
                pixels.append(data[i:i+3] if r == 255 else data[i:i+3][::-1])
    require(pixels, 'fully transparent landscape texture')
    return bytes(round(sum(c)/len(c)) for c in zip(*pixels))


def sources(archives, loose):
    index = {}
    for path in archives:
        with path.open('rb') as stream:
            for e in archive.entries(stream):
                if e.name.startswith(('textures/landscape/', 'meshes/landscape/lod/', 'textures/landscapelod/generated/')):
                    index[e.name] = (path, e)
    index.update(loose)
    return index


def asset(index, key):
    require(key in index, f'missing asset {key}')
    path, entry = index[key]
    with path.open('rb') as stream:
        if entry:
            return archive.read(stream, entry)
        require(path.stat().st_size <= archive.LIMIT, 'oversized loose texture')
        return stream.read(archive.LIMIT)


def cell_packet(slots, data, colour):
    """Send only relevant fields to the native baker. Resolve FormIDs in the owning plugin."""
    packet = bytearray()
    mask = 7
    for tag, value in fields(data):
        if tag == b'DATA':
            require(len(value) == 4, 'bad LAND flags')
            mask = value[0]
            continue
        if tag in (b'ATXT', b'BTXT', b'VTXT') and not mask & 4:
            continue
        if tag == b'VCLR' and not mask & 2:
            continue
        if tag in (b'ATXT', b'BTXT'):
            require(len(value) == 8, 'bad texture field')
            raw, = struct.unpack_from('<I', value)
            value = colour(resolve(raw, slots) if raw else 0) + value[4:5]
        elif tag not in (b'VHGT', b'VCLR', b'VTXT'):
            continue
        require(len(value) < 65536, 'oversized terrain field')
        packet += struct.pack('<4sH', tag, len(value)) + value
    return bytes(packet)
