"""Audit baked files against independently accumulated height deltas at retained vertices."""
from itertools import accumulate
from pathlib import Path
import struct
import sys

from records import fields, read, require
from generate import inputs, files
from argparse import Namespace


def heights(data):
    raw = dict(fields(data))[b'VHGT']
    origin, = struct.unpack_from('<f', raw)
    delta = struct.unpack_from('<1089b', raw, 4)
    for y, start in enumerate(accumulate(delta[::33])):
        if y % 4 == 0:
            row = delta[33*y+1:33*y+33]
            for x, value in enumerate(accumulate(row, initial=start)):
                if x % 8 == y % 8:
                    yield x, y, 8*round(origin+value)


def audit(root, terrain, world):
    tiles, reference, centres, extra = {}, {}, {}, {}
    samples, joins = 0, 0
    grid = terrain.grid(world)
    for x, y in sorted(grid, key=lambda p: p[::-1]):
        for i, j, height in heights(grid[x,y][1]):
            target = centres if i%8 else reference
            target[x*4+i//8, y*4+j//8] = height
    for p in (root/'Meshes/Landscape/LOD').glob('*.nif'):
        w, x, y, size, ext = p.name.split('.')
        if int(w) & 0xffffffff != world:
            continue
        x, y = int(x), int(y)
        raw = p.read_bytes()
        require(struct.unpack_from('<3f', raw, 120) == (x*4096, y*4096, 0), 'wrong world translation')
        n, = struct.unpack_from('<H', raw, 193)
        require(n >= 129*129+4*129 and size == '32', 'unexpected grid')
        vertices = list(struct.iter_unpack('<fff', raw[198:198+12*129*129]))
        for vx, vy, h in struct.iter_unpack('<fff', raw[198+12*129*129:198+12*(n-4*129)]):
            require(vx%1024 == vy%1024 == 512, 'bad refinement coordinate')
            extra[x*4+int(vx//1024), y*4+int(vy//1024)] = h
        z = tiles[x,y] = []
        for k, (vx, vy, h) in enumerate(vertices):
            i, j = k%129, k//129
            require((vx, vy) == (i*1024, j*1024), 'incorrect XY')
            key = (x*4+i, y*4+j)
            if key in reference:
                require(abs(h-reference[key]) <= .01, f'height mismatch {key}')
                samples += 1
            z.append(h)
        for f in files(p.stem)[1:]:
            b = (root/f).read_bytes()
            require(len(b) == 699192 and b[84:88] == b'DXT1' and b[28] == 11, f'wrong DDS {f}')
    for (x,y), z in tiles.items():
        if (x+32,y) in tiles:
            require(z[128::129] == tiles[x+32,y][::129], 'east seam')
            joins += 1
        if (x,y+32) in tiles:
            require(z[-129:] == tiles[x,y+32][:129], 'north seam')
            joins += 1
    errors = []
    for (x,y), h in centres.items():
        tile = tiles.get((x//128*32, y//128*32))
        if tile:
            at = y%128*129+x%128
            # The strip diagonal connects the north-west and south-east vertices.
            errors.append(abs(h-extra.get((x,y), (tile[at+129]+tile[at+1])/2)))
    require(samples and errors, 'no LAND samples tested')
    require(max(errors) <= 192, 'refinement tolerance exceeded')
    errors.sort()
    print(f'{len(errors)} centre errors: mean {sum(errors)/len(errors):.2f}, '
          f'p95 {errors[int(.95*len(errors))]}, max {errors[-1]}')
    print(f'{world}: {len(tiles)} tiles, {samples} retained LAND vertices, {joins} equal seams')


if __name__ == '__main__':
    data, order, cache, *worlds = sys.argv[1:]
    paths, _, _ = inputs(Namespace(data=Path(data), order=Path(order), plugins=None, archive=None))
    terrain = read(paths)
    for world in worlds or ['60']:
        audit(Path(cache)/'Data', terrain, int(world, 0))
