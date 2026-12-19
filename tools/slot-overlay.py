#!/usr/bin/env python3
"""A mod's loose files laid over the game's Data folders for a parallel harness slot, without touching the game.

  slot-overlay.py <game Data> <mod folder> <out folder> [--skip NAME ...]

For every folder at the mod's top (Shaders, Textures, Meshes, ...; not OBSE, which goes in with the runner's
--plugin, and nothing named with --skip) it makes <out>/<Name>: a folder of links that reads as the game's own
folder with the mod's files on top. A folder both have is made anew and walked; anything only one side has is one
link; a file both have is the mod's. Names are matched without regard to case, as the game opens them, and keep the
game's spelling. Prints the runner's arguments: --data-from <Name>=<out>/<Name> for each."""
import os, shutil, sys


def entries(folder):
    return {name.lower(): name for name in os.listdir(folder)} if folder and os.path.isdir(folder) else {}


def merge(game, mod, out, counts):
    os.makedirs(out)
    theirs, ours = entries(game), entries(mod)
    for key in sorted(set(theirs) | set(ours)):
        name = theirs.get(key, ours.get(key))
        g = os.path.join(game, theirs[key]) if key in theirs else None
        m = os.path.join(mod, ours[key]) if key in ours else None
        target = os.path.join(out, name)
        if g and m and os.path.isdir(g) and os.path.isdir(m):
            merge(g, m, target, counts)
        else:
            os.symlink(os.path.abspath(m or g), target)
            counts['mod' if m else 'game'] += 1
            counts['over'] += 1 if (m and g) else 0


def main():
    args = [a for a in sys.argv[1:]]
    skip = {'obse', 'docs'}
    while '--skip' in args:
        i = args.index('--skip')
        skip.add(args[i + 1].lower())
        del args[i:i + 2]
    if len(args) != 3:
        sys.exit(__doc__)
    game, mod, out = args
    if os.path.exists(out):
        shutil.rmtree(out)
    theirs = entries(game)
    told = []
    for key, name in sorted(entries(mod).items()):
        if key in skip or not os.path.isdir(os.path.join(mod, name)):
            continue
        shown = theirs.get(key, name)
        counts = {'mod': 0, 'game': 0, 'over': 0}
        merge(os.path.join(game, theirs[key]) if key in theirs else None, os.path.join(mod, name), os.path.join(out, shown), counts)
        print(f'# {shown}: {counts["mod"]} links to the mod ({counts["over"]} over a file or folder of the game), {counts["game"]} to the game', file=sys.stderr)
        told.append(f'--data-from {shown}={os.path.abspath(os.path.join(out, shown))}')
    print(' '.join(told))


if __name__ == '__main__':
    main()
