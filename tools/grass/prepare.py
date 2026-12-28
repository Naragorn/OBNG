"""Warm a few exterior areas with the original grass builder in an isolated OBVR run."""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

HEADER = struct.Struct('<4sIQII')
CACHE = 'OBNG-Grass.bin'


def placements(path):
    """Check the wire format independently and return exact submitted bytes by input key."""
    if not HEADER.size <= path.stat().st_size <= HEADER.size + 8192 * 1176:
        raise ValueError('invalid snapshot size')
    data = path.read_bytes()
    magic, count, profile, size, expected = HEADER.unpack_from(data)
    if magic != b'OGC1' or size != len(data) or not 1 <= count <= 8192:
        raise ValueError('invalid snapshot header')
    checksum = 2166136261
    for byte in memoryview(data)[HEADER.size:]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    if checksum != expected:
        raise ValueError('snapshot checksum mismatch')
    patches = {}
    offset = HEADER.size
    for _ in range(count):
        if offset + 152 > size:
            raise ValueError('truncated record')
        key = data[offset:offset+112]
        blades, = struct.unpack_from('<I', data, offset + 148)
        end = offset + 152 + 16 * blades
        if key in patches or not 1 <= blades <= 64 or end > size:
            raise ValueError('invalid or duplicate grass patch')
        patches[key] = data[offset+112:end]
        offset = end
    if offset != size:
        raise ValueError('trailing snapshot bytes')
    return profile, patches


def scenario(world, cells):
    if not re.fullmatch('[a-zA-Z_][a-zA-Z_0-9]{0,62}', world):
        raise ValueError('expected a worldspace editor ID')
    if not 1 <= len(cells) <= 16 or any(abs(coord) > 2047 for cell in cells for coord in cell):
        raise ValueError('expected 1 to 16 exterior cells within +/-2047')
    lines = ['ini Render GrassAllAround=0', 'console-at area0 tgm', 'console-at area0 tai',
             'console-at area0 set timescale to 0', 'expect HandScript: finished', 'reject HandScript: WARNING']
    for i, (x, y) in enumerate(cells):
        lines.append(f'console-at area{i} cow {world} {x} {y}')
    lines.append('wait 8')
    for i in range(len(cells)):
        lines.extend([f'mark area{i}', 'wait 9', 'head yaw 100', 'wait 1', 'head yaw 0', 'wait 1'])
    lines.extend(['mark complete', 'wait 12'])  # Leave a full publication interval.
    return '\n'.join(lines) + '\n'


def prepare(args):
    script = scenario(args.world, args.cell)
    if args.dll.name.lower() != 'obng.dll' or args.ini.name.lower() != 'obng.ini':
        raise ValueError('expected OBNG.dll and OBNG.ini')
    if not 40 <= args.minimum <= 255 or not 0 <= args.fade < args.end <= 16000:
        raise ValueError('check minimum spacing and fade distances')
    if args.output.exists():
        raise ValueError('choose a new output directory')
    args.output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as temp:
        work = Path(temp).resolve()
        target = work / CACHE
        hand = work / 'obng-grass-prepare.txt'
        hand.write_text(script, encoding='ascii')
        cmd = [sys.executable, args.runner[0], hand, *args.runner[1:], '--headless', '--parallel', '--no-steamvr',
               '--exclusive', '--plugin', args.dll.resolve(), '--plugin', args.ini.resolve(),
               '--data-from', f'OBNGGrassOutput={work}', '--run-timeout', str(100 + 20 * len(args.cell)),
               '--plugin-set', 'OBNG.ini:Route:GrassChunkIndex=0', '--plugin-set', 'OBNG.ini:Route:GrassCache=1',
               '--plugin-set', 'OBNG.ini:Route:GrassCacheDisk=2', '--plugin-set', 'OBNG.ini:Fix:GrassAllAround=1',
               '--plugin-set', 'OBNG.ini:Updates:CheckForUpdates=0',
               '--game-ini', f'Grass:iMinGrassSize={args.minimum}', '--game-ini', f'Grass:fGrassEndDistance={args.end}',
               '--game-ini', f'Grass:fGrassStartFadeDistance={args.fade}']
        subprocess.run(cmd, check=True)
        if not target.is_file():
            raise ValueError('no snapshot, inspect the run log for grass and profile availability')
        _, records = placements(target)
        args.output.mkdir()
        (args.output / CACHE).write_bytes(target.read_bytes())
        cells = {struct.unpack_from('<ii', key, 12) for key in records}
        print(f'{len(records)} patches in {len(cells)} exterior cells saved to {args.output / CACHE}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll', type=Path, required=True)
    parser.add_argument('--ini', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--world', default='Tamriel')
    parser.add_argument('--cell', nargs=2, type=int, action='append', required=True, metavar=('X', 'Y'))
    parser.add_argument('--minimum', type=int, default=80)
    parser.add_argument('--end', type=int, default=8000)
    parser.add_argument('--fade', type=int, default=7000)
    parser.add_argument('--runner', nargs=argparse.REMAINDER, help='OBVR runner and optional slot arguments, last')
    args = parser.parse_args()
    if not args.runner:
        parser.error('specify --runner followed by the hand-script-run.py path')
    try:
        prepare(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
