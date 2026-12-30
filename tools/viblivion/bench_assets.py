#!/usr/bin/env python3
"""Stage and fingerprint official assets once, outside any measured run."""

import argparse
import json
from pathlib import Path
import subprocess

from bench_plan import INI_SHA, PLUGINS, PROJECT, SAVE, SAVE_SHA, digest


def inventory(folder):
    files = sorted(folder.rglob('*'))
    if any(p.is_symlink() for p in files):
        raise ValueError('input tree contains a symbolic link')
    return {str(p.relative_to(folder)): digest(p) for p in files if p.is_file()}


def build(game, saves, folder):
    if not folder.resolve().is_relative_to(PROJECT/'build-engine'):
        raise ValueError('stage only inside build-engine')
    folder.mkdir(parents=True)
    data = game/'Data'
    plugins = PLUGINS.read_text().splitlines()
    archives = ['Oblivion - '+name+'.bsa' for name in
                ('Meshes', 'Misc', 'Sounds', 'Textures - Compressed', 'Voices1', 'Voices2')]
    archives += ['DLCShiveringIsles - '+name+'.bsa' for name in ('Meshes', 'Sounds', 'Textures', 'Voices')]
    archives += [Path(name).stem+'.bsa' for name in plugins[2:]
                 if name not in ('DLCMehrunesRazor.esp', 'DLCSpellTomes.esp')]
    paths = [data/name for name in plugins + archives]
    paths.extend(data/'Shaders'/f'shaderpackage{i:03}.sdp' for i in range(1, 20))
    paths.append(data/'Textures/Effects/TerrainNoise.dds')
    template, save = game/'Oblivion_default.ini', saves/(SAVE+'.ess')
    if digest(template) != INI_SHA or digest(save) != SAVE_SHA:
        raise ValueError('unexpected save or retail template')
    for src in [*paths, template, save, PLUGINS]:
        dest = folder/(src.relative_to(game) if src.is_relative_to(game) else src.name)
        dest.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['cp', '--reflink=auto', '--preserve=timestamps', src, dest], check=True)
    (folder/'Data/Music').mkdir()
    (folder/'Data/Video').mkdir()
    report = inventory(folder)
    (folder.parent/'assets.json').write_text(json.dumps(report, indent=2)+'\n')
    print(len(report), 'assets', digest(folder.parent/'assets.json'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    steam = Path.home()/'.local/share/Steam/steamapps'
    parser.add_argument('folder', type=Path)
    parser.add_argument('--game', type=Path, default=steam/'common/Oblivion')
    parser.add_argument('--saves', type=Path, default=steam/'compatdata/22330/pfx/drive_c/users/steamuser'
                        /'Documents/My Games/Oblivion/Saves')
    args = parser.parse_args()
    build(args.game, args.saves, args.folder)


if __name__ == '__main__':
    main()
