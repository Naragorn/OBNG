"""Independently count DXT5 texels passing Oblivion's distant tree alpha test."""
from pathlib import Path
import struct
import sys


def audit(data):
    if data[:8] != b'DDS |\0\0\0' or data[84:88] != b'DXT5' or len(data) < 128:
        raise ValueError('invalid DDS')
    height, side, size, _, levels = struct.unpack_from('<5I', data, 12)
    if side != height or size != side*side or side not in (128,256,512) or levels != side.bit_length():
        raise ValueError('invalid dimensions')
    offset, counts = 128, []
    for i in range(levels):
        w = side >> i
        visible = 0
        for _ in range(max(1, w*w//16)):
            if offset+16 > len(data):
                raise ValueError('missing BC3 block')
            a, b = data[offset:offset+2]
            if (a,b) != (255,0):
                raise ValueError('unexpected alpha endpoints')
            bits = int.from_bytes(data[offset+2:offset+8], 'little')
            for pixel in range(16):
                if pixel//4 < w and pixel%4 < w:
                    visible += (bits & 7) in (0,2,3,4,5)
                bits >>= 3
            offset += 16
        counts.append(visible)
        if abs(visible-counts[0]/4**i) > .5:
            raise ValueError(f'coverage drift at mip {i}')
    if offset != len(data) or not 0 < counts[0] < side*side:
        raise ValueError('invalid size or empty silhouette')
    return counts


if __name__ == '__main__':
    paths = sorted(Path(sys.argv[1]).rglob('*.dds'))
    if not paths:
        sys.exit('no billboards found')
    for path in paths:
        print(path.name, *audit(path.read_bytes()))
