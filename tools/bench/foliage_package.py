#!/usr/bin/env python3
"""Build a private forest experiment for --data-from Shaders=DIR. Never deploy this package.

Only the observed GREATER alpha-test state makes the discarded RGB irrelevant.
There is no run-time state guard in a shader package. Supply an unmodified local
Shaders directory and a fresh output directory under the worktree.
"""

import argparse
import hashlib
from pathlib import Path
import struct

PACKAGE = 'shaderpackage017.sdp'
STOCK = '50d24b5b63d6b7b7b0381c4eebd8da11b467f38201dbf88d504fa8cc8e3e72cc'
GRASS = 'GRASS2004.pso'
LEAF = 'STLEAF2001.pso'
EXPECTED = {
    GRASS: 'ba6ead936609a31997797afcbb0d2c580b7cd6c3afb59eca4f5d5c634bee329e',
    LEAF: 'b0a3e13251b52eb79517e854269061dacf6f4745c2d95027fbb7ac6583e3a594',
}

# D3DSIO_IFC NE r0.w, c0.z. Leave the output move outside the block.
NONZERO = (0x02050029, 0x80FF0000, 0xA0AA0000)
END_IF = (0x0000002B,)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def programs(data):
    if len(data) < 12:
        raise ValueError('missing package header')
    version, count, size = struct.unpack_from('<III', data)
    if version != 100 or size != len(data) - 12 or not count:
        raise ValueError('unexpected package header')
    offset = 12
    for _ in range(count):
        if offset + 260 > len(data):
            raise ValueError('short program header')
        field = data[offset:offset+256]
        length, = struct.unpack_from('<I', data, offset + 256)
        offset += 260
        if not length or length % 4 or offset + length > len(data):
            raise ValueError('invalid program length')
        yield field, data[offset:offset+length]
        offset += length
    if offset != len(data):
        raise ValueError('unexpected trailing bytes')


def derivatives(pair, uv):
    # DSX and DSY before divergence, using r3.xy through r6.xy.
    dx = 3 + pair * 2
    return (0x0200005B, 0x80030000 | dx, uv, 0x0200005C, 0x80030000 | (dx + 1), uv)


def gradient_sample(pair, lookup):
    # TEXLDD keeps the input, sampler, destination and precision of the original lookup.
    dx = 3 + pair * 2
    return (0x0500005D, *lookup[1:], 0x80E40000 | dx, 0x80E40000 | (dx + 1))


def grass(words):
    # The three original alpha operations depend only on diffuse alpha,
    # c3, the embedded constants and t5.w. The RGB instructions do not read r0.w.
    shadow, mask = words[99:103], words[103:107]
    diffuse = words[107:111]
    alpha = words[137:141] + words[145:150] + words[155:159]
    lighting = words[111:137] + words[141:145] + words[150:155]
    gradients = derivatives(0, shadow[2]) + derivatives(1, mask[2])
    samples = gradient_sample(0, shadow) + gradient_sample(1, mask)
    return words[:99] + diffuse + alpha + gradients + NONZERO + samples + lighting + END_IF + words[159:]


def leaf(words):
    # c0 is unused in this exact program. The sole texture read already supplies final alpha.
    zero = (0x05000051, 0xA00F0000, 0, 0, 0, 0)
    return words[:37] + zero + words[37:53] + NONZERO + words[53:70] + END_IF + words[70:]


def rewrite(name, code):
    if name not in EXPECTED or digest(code) != EXPECTED[name]:
        raise ValueError('unrecognized shader')
    words = struct.unpack(f'<{len(code)//4}I', code)
    result = grass(words) if name == GRASS else leaf(words)
    return struct.pack(f'<{len(result)}I', *result)


def build(source, selected):
    if digest(source) != STOCK:
        raise ValueError('requires the checked stock package 017')
    if not selected or not set(selected) <= EXPECTED.keys():
        raise ValueError('unknown selection')
    changed = set()
    out = bytearray(source[:12])
    for field, code in programs(source):
        name = field.split(b'\0', 1)[0].decode('ascii')
        if name in selected:
            if name in changed:
                raise ValueError('duplicate shader')
            changed.add(name)
            code = rewrite(name, code)
        out.extend(field + struct.pack('<I', len(code)) + code)
    if changed != set(selected):
        raise ValueError('missing shader')
    struct.pack_into('<I', out, 8, len(out) - 12)
    return bytes(out)


def write_trial(folder, out, selected):
    result = build((folder / PACKAGE).read_bytes(), selected)
    paths = sorted(folder.iterdir())
    if not all(p.is_file() and p.suffix.lower() == '.sdp' for p in paths):
        raise ValueError('expected only shader packages')
    out.mkdir()
    for path in paths:
        data = result if path.name == PACKAGE else path.read_bytes()
        with (out / path.name).open('xb') as f:
            f.write(data)
    return digest(result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--only', choices=('grass', 'leaves'))
    args = parser.parse_args()
    choice = {'grass': {GRASS}, 'leaves': {LEAF}, None: set(EXPECTED)}
    print(write_trial(args.source, args.out, choice[args.only]))
