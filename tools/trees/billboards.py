"""Generate missing TES4 tree billboards in a private mod cache before launch."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from profile_trees import asset, inventory, require, safe, signature, sources
from generate import digest
from check_billboards import audit
from launch import activate, locked

HERE = Path(__file__).resolve().parent
HEADER = struct.Struct('<4s4I64s260s')


def geometry(path, tree, key):
    with path.open('rb') as stream:
        raw = stream.read(HEADER.size)
    require(len(raw) == HEADER.size, f'incomplete capture {path.name}')
    magic, form, seed, wood, foliage, fingerprint, bark = HEADER.unpack(raw)
    require(magic == b'OTG1' and (form, seed) == (tree.form, tree.seed) and fingerprint == key.encode(),
            f'failed or stale capture {path.name}')
    require(0 < wood+foliage <= 640000 and path.stat().st_size == HEADER.size+96*(wood+foliage),
            f'bad capture length {path.name}')
    name = bark.split(b'\0')[0].decode('cp1252').lower().split('/')[-1]
    wood_path = 'textures/trees/branches/'+safe(Path(name).stem)+'.dds' if wood else ''
    leaf_path = 'textures/trees/leaves/'+safe(tree.icon) if foliage else ''
    return wood_path, leaf_path


def capture(args, work, missing):
    require(len(missing) <= 2048, 'too many trees for one slot')
    require(args.runner and args.dll, 'uncached geometry requires --dll and --runner, run the prebuild first')
    require(args.dll.name.lower() == 'obngtreecapture.dll', 'expected OBNGTreeCapture.dll')
    requests = work/'OBNGTreeCapture.txt'
    requests.write_text(''.join(t.request(key) for t, key in missing), encoding='ascii')
    command = [sys.executable, args.runner[0], HERE.parent/'hand-scripts/obng-tree-capture.txt',
               '--headless', '--parallel', '--no-steamvr', '--exclusive', *args.runner[1:],
               '--plugin', args.dll.resolve(), '--plugin', requests,
               '--data-from', f'OBNGTreeOutput={work}']
    try:
        subprocess.run(command, check=True)
    finally:
        log = work/'OBNGTreeCapture.log'
        if log.is_file():
            log.replace(args.output/'capture.log')
    for tree, key in missing:
        source = work/f'OBNGTree-{tree.form:08x}.otg'
        require(source.is_file(), f'no capture for {tree.model}, check slot load order and capture log')
        geometry(source, tree, key)
        source.replace(args.output/f'{key}.otg')


def bake(args, work, todo, index, old):
    keys = [(tree, tree.key(index)) for tree in todo.values()]
    cache = args.output/'Data'
    objects = old.get('geometry', {})
    pending = [(tree, k) for tree, k in keys if k not in objects or
               not (args.output/f'{k}.otg').is_file() or digest(args.output/f'{k}.otg') != objects[k]]
    if pending:
        capture(args, work, pending)
    result = dict(geometry=dict(objects), files={})
    renderer = digest(args.engine) if keys else None
    rebuilt = 0
    for tree, key in keys:
        mesh = args.output/f'{key}.otg'
        mesh_hash = result['geometry'][key] = digest(mesh)
        textures = [asset(index, path) if path else b'' for path in geometry(mesh, tree, key)]
        params = [renderer, mesh_hash, tree.height, args.side, *(hashlib.sha256(d).hexdigest() for d in textures)]
        prior = old.get('files', {}).get(tree.output, {})
        cached = cache/tree.output
        if prior.get('inputs') == params and cached.is_file() and digest(cached) == prior['hash']:
            result['files'][tree.output] = prior
            continue
        dest = work/tree.output
        dest.parent.mkdir(parents=True, exist_ok=True)
        for material, data in zip(('bark','leaves'), textures):
            (work/material).write_bytes(data)
        subprocess.run([args.engine, mesh, work/'bark', work/'leaves',
                        str(tree.height if tree.height > 0 else 1400), str(args.side), dest], check=True)
        audit(dest.read_bytes())
        result['files'][tree.output] = dict(inputs=params, hash=digest(dest))
        rebuilt += 1
    print(f'Tree LOD: {len(pending)} captured, {rebuilt} baked, {len(keys)-rebuilt} reused')
    return result


def snapshot(args, paths):
    code = ['billboards.py', 'check_billboards.py', 'profile_trees.py', '../landscape/generate.py', '../landscape/records.py',
            '../landscape/materials.py', '../assets/archive.py']
    return dict(inputs=signature(paths), side=args.side, scripts=[digest(HERE/name) for name in code],
                engine=digest(args.engine) if args.engine.is_file() else None)


def stage(args):
    root = args.output
    cache, state = root/'Data', root/'trees.json'
    require(not any(p.is_symlink() for p in root.rglob('*')), 'linked tree cache')
    old = json.loads(state.read_text()) if state.exists() else {}
    existing = {p.relative_to(cache).as_posix() for p in cache.rglob('*') if p.is_file()}
    require(existing <= old.get('files', {}).keys(), 'unmanaged files in tree cache')
    paths = sources(args)
    before = snapshot(args, paths)
    if (sys.platform == 'linux' and not args.verify_inputs and old.get('snapshot') == before
            and existing == old['files'].keys() and all(digest(cache/k) == old['files'][k]['hash'] for k in existing)):
        print(f'Tree LOD current ({len(existing)} generated billboards)')
        return cache
    todo, counts, index = inventory(paths)
    print(f"Tree LOD: {len(paths[0])} plugins, {counts['records']} winners, {counts['existing']} supplied, "
          f"{counts['small']} small, {counts['empty']} empty, {len(todo)} missing", flush=True)
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        work = Path(tmp)
        result = bake(args, work, todo, index, old)
        result['snapshot'] = before
        require(snapshot(args, sources(args)) == before, 'tree inputs changed during generation')
        for path in result['files']:
            if (work/path).is_file():
                (cache/path).parent.mkdir(exist_ok=True, parents=True)
                (work/path).replace(cache/path)
        for path in existing-result['files'].keys():
            (cache/path).unlink()
        (work/'state').write_text(json.dumps(result, indent=2)+'\n')
        (work/'state').replace(state)
    return cache


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--order', type=Path)
    mode.add_argument('--plugins', type=Path)
    parser.add_argument('--archive', type=Path, action='append')
    parser.add_argument('--engine', type=Path, default=HERE.parents[1]/'build-trees/obng-trees')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--side', type=int, choices=(128,256,512), default=256)
    parser.add_argument('--dll', type=Path)
    parser.add_argument('--verify-inputs', action='store_true')
    parser.add_argument('--scan', action='store_true')
    action = parser.add_mutually_exclusive_group()
    action.add_argument('--launch', nargs=argparse.REMAINDER)
    action.add_argument('--runner', nargs=argparse.REMAINDER)
    # Proton's own '--' has to survive argparse's end-of-options handling.
    argv = sys.argv[1:]
    split = next((i+1 for i, word in enumerate(argv) if word in ('--launch', '--runner')), len(argv))
    args = parser.parse_args(argv[:split])
    if args.launch is not None:
        args.launch = argv[split:]
    if args.runner is not None:
        args.runner = argv[split:]
        if not args.runner:
            parser.error('--runner needs a harness script')
    if args.scan:
        if args.launch is not None or args.runner is not None:
            parser.error('--scan does not run a command')
        todo, counts, _ = inventory(sources(args))
        print(json.dumps(dict(**counts, missing=list(todo)), indent=2))
        return 0
    if not args.output or (args.launch is not None and (not args.plugins or not args.launch)):
        parser.error('expected --output, --launch requires --plugins and a blocking game command')
    args.output = args.output.resolve()
    data = args.data.resolve()
    require(args.output != data and data not in args.output.parents and args.output not in data.parents,
            'use a separate tree cache')
    with locked(args.output):
        cache = stage(args)
        if args.launch:
            return activate(args.data, cache, args.launch)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f'Tree LOD: {error}')
