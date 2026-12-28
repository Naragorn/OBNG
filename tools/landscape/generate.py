"""Generate Oblivion landscape LOD in a dedicated private cache before launch."""
import argparse
import functools
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import records
from records import require
from launch import activate, locked
from materials import asset, average, cell_packet, sources

HERE = Path(__file__).resolve().parent
MESH = 'Meshes/Landscape/LOD'
MAP = 'Textures/LandscapeLOD/Generated'


def files(stem):
    return [f'{MESH}/{stem}.nif', f'{MAP}/{stem}.dds', f'{MAP}/{stem}_fn.dds']


def priority(path):
    with path.open('rb') as stream:
        head = stream.read(12)
    require(len(head) == 12 and head[:4] == b'TES4', f'bad header {path}')
    return not (head[8] & 1), path.stat().st_mtime_ns // 100


def plugin_inputs(args):
    data = args.data
    names = {}
    for p in data.iterdir():
        if p.suffix.lower() in ('.esp', '.esm', '.bsa'):
            require(p.name.lower() not in names, f'case collision {p.name}')
            names[p.name.lower()] = p
    lines = (args.order or args.plugins).read_text(encoding='utf-8-sig').splitlines()
    active = [s.strip().lower() for s in lines if s.strip() and not s.strip().startswith('#')]
    if args.plugins and 'oblivion.esm' not in active:
        active.insert(0, 'oblivion.esm')
    require(all(n in names and n.endswith(('.esp', '.esm')) for n in active), 'missing or invalid plugin')
    paths = [names[n] for n in active]
    if args.plugins:
        paths.sort(key=priority)
        if len(set(map(priority, paths))) != len(paths):
            print('Landscape: tied timestamps, using Plugins.txt order within ties as in LodLists', file=sys.stderr)
    require(paths and paths[0].name.lower() == 'oblivion.esm', 'expected Oblivion.esm first')
    if args.archive:
        archives = args.archive
    else:
        archives = [names[n] for n in ('oblivion - meshes.bsa', 'oblivion - textures - compressed.bsa') if n in names]
        for plugin in paths[1:]:
            stem = plugin.stem.lower()
            archives.extend(names[n] for n in sorted(names) if n.endswith('.bsa') and
                            (n == stem+'.bsa' or n.startswith(stem+' - ')))
    return paths, archives


def inputs(args):
    paths, archives = plugin_inputs(args)
    data = args.data
    loose = {}
    for root in data.iterdir():
        if root.name.lower() != 'textures':
            continue
        for folder in root.iterdir():
            if folder.name.lower() == 'landscape':
                for p in folder.rglob('*'):
                    if p.suffix.lower() == '.dds':
                        key = p.relative_to(data).as_posix().lower()
                        require(key not in loose, f'duplicate texture {key}')
                        loose[key] = (p, None)
    return paths, archives, loose


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def stamp(path):
    s = path.stat()
    return [str(path.absolute()), s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns]


def snapshot(args, sources):
    paths, archives, loose = sources
    code = [HERE / p for p in ('generate.py', 'records.py', 'materials.py', '../assets/archive.py')]
    return dict(order=[stamp(p) for p in paths], archives=[stamp(p) for p in archives],
                loose=[stamp(loose[k][0]) for k in sorted(loose)], world=args.world, tile=args.tile,
                fallback=args.default_missing, engine=digest(args.engine), scripts=[digest(p) for p in code])


def packets(terrain, index, world, only, missing):
    @functools.cache
    def colour(form):
        require(form in terrain.textures, f'unresolved LTEX {form:08x}')
        key = 'textures/landscape/' + terrain.textures[form]
        if form and key not in index and missing is not None:
            missing.add(key)
            return colour(0)
        try:
            return average(asset(index, key))
        except ValueError as exc:
            raise ValueError(f'{key}: {exc}') from exc

    grid = terrain.grid(world)
    origins = {(x//32*32, y//32*32) for x, y in grid}
    if only:
        require(tuple(only) in origins, f'no LAND at tile {only}')
        origins = {tuple(only)}
    require(origins, 'no exterior LAND')
    for x, y in sorted(origins):
        signed = world if world < 2**31 else world-2**32
        stem = f'{signed}.{x:02}.{y:02}.32'
        packet = bytearray(struct.pack('<ii', x, y) + colour(0))
        full = all((x+i, y+j) in grid for j in range(32) for i in range(32))
        for filename in files(stem):
            data = b'' if full else asset(index, filename.lower())
            packet += struct.pack('<I', len(data)) + data
        # Beyond the play area even neighbouring stock meshes can disagree.
        # Include every touching stock edge so a corner has the same candidates on all sides.
        for dy in (-32, 0, 32):
            for dx in (-32, 0, 32):
                if dx == dy == 0:
                    continue
                other = files(f'{signed}.{x+dx:02}.{y+dy:02}.32')[0].lower()
                data = asset(index, other) if not full and other in index else b''
                packet += struct.pack('<I', len(data)) + data
        # The same south-to-north, west-to-east order on both sides of a seam.
        for j in range(34):
            for i in range(34):
                key = (x+i-1, y+j-1)
                if key in grid:
                    body = cell_packet(*grid[key], colour)
                    packet += struct.pack('<BBI', i, j, len(body)) + body
        yield stem, packet


def matches(root, hashes):
    return all((root/p).is_file() and digest(root/p) == h for p, h in hashes.items())


def output_files(root):
    return {p.relative_to(root).as_posix() for p in root.rglob('*') if not p.is_dir()}


def build(args, cache, temp, old, selected, signature):
    paths, archives, loose = selected
    index = sources(archives, loose)
    terrain = records.read(paths)
    patches, hashes = {}, {}
    same_engine = old.get('inputs', {}).get('engine') == signature['engine']
    missing = set() if args.default_missing else None
    for world in args.world:
        for stem, packet in packets(terrain, index, world, args.tile, missing):
            patches[stem] = hashlib.sha256(packet).hexdigest()
            out = files(stem)
            previous = {p: old.get('files', {}).get(p) for p in out}
            if same_engine and old['tiles'].get(stem) == patches[stem] and matches(cache, previous):
                hashes.update(previous)
                continue
            print(f'Baking {stem}', flush=True)
            blob = temp / 'packet'
            blob.write_bytes(packet)
            subprocess.run([args.engine, blob, temp/stem], check=True)
            for p in out:
                hashes[p] = digest(temp / Path(p).name)
    require(snapshot(args, inputs(args)) == signature, 'inputs changed while baking')
    return dict(tiles=patches, files=hashes, inputs=signature, missing=sorted(missing or []))


def warnings(state):
    for key in state.get('missing', []):
        print(f'Landscape: using default.dds for missing {key}', file=sys.stderr)


def stage(args):
    root = args.output.resolve()
    require(not root.is_relative_to(args.data.resolve()), 'choose a private cache outside Data')
    state, cache = root/'terrain.json', root/'Data'
    require(not cache.is_symlink() and not any(p.is_symlink() for p in cache.rglob('*')), 'linked cache path')
    old = json.loads(state.read_text()) if state.exists() else {}
    existing = output_files(cache)
    require(existing <= old.get('files', {}).keys(), 'unmanaged files in landscape cache')
    selected = inputs(args)
    signature = snapshot(args, selected)
    reusable = sys.platform == 'linux' and not args.verify_inputs
    if reusable and old.get('inputs') == signature and matches(cache, old['files']):
        warnings(old)
        print(f"Landscape current ({len(old['tiles'])} tiles)")
        return cache
    with tempfile.TemporaryDirectory(dir=root) as work:
        temp = Path(work)
        result = build(args, cache, temp, old, selected, signature)
        for p in result['files']:
            source = temp/Path(p).name
            if source.is_file():
                (cache/p).parent.mkdir(exist_ok=True, parents=True)
                source.replace(cache/p)
        for p in existing - result['files'].keys():
            (cache/p).unlink()
        (temp/'state').write_text(json.dumps(result, indent=2)+'\n')
        (temp/'state').replace(state)
    warnings(result)
    print(f"Landscape ready in {cache} ({len(result['tiles'])} tiles)")
    return cache


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--order', type=Path, help='Resolved order, one plugin per line')
    mode.add_argument('--plugins', type=Path, help='Plugins.txt sorted by master flag and timestamp')
    parser.add_argument('--archive', type=Path, action='append', help='Explicit BSA order, last wins')
    parser.add_argument('--world', type=lambda v: int(v, 0), action='append', help='Resolved world FormID, default 60')
    parser.add_argument('--tile', type=int, nargs=2, metavar=('X','Y'), help='Single tile origin in cells')
    parser.add_argument('--default-missing', action='store_true', help='Warn and substitute default.dds for missing LTEX images')
    parser.add_argument('--verify-inputs', action='store_true', help='Re-read even with unchanged metadata')
    parser.add_argument('--launch', action='store_true', help='Follow with a blocking Linux game command')
    argv = sys.argv[1:]
    split = argv.index('--launch') + 1 if '--launch' in argv else len(argv)
    args = parser.parse_args(argv[:split])
    if args.launch and (not argv[split:] or not args.plugins or args.tile):
        parser.error('--launch needs --plugins, whole worlds and a blocking game command')
    args.world = sorted(set(args.world or [60]))
    try:
        with locked(args.output):
            cache = stage(args)
            if args.launch:
                return activate(args.data, cache, argv[split:])
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f'Landscape: {exc}')


if __name__ == '__main__':
    sys.exit(main())
