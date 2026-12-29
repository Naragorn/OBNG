#!/usr/bin/env python3
"""Write a matched pair of private, full-rate asset benchmark settings to a new folder."""

import argparse
from pathlib import Path

import full_rate


# Keep the rest of the engine, including safety guards, at the same settings.
# BetterCitiesShapes competes for the MeshMerge site. Generated LOD lists,
# grass placement, replacement content and scheduling changes are out of scope.
ASSET_ROUTES = """
AssetOptimizer MeshMerge MeshTidy MeshCollision JoinBodies ArchiveInflate
StripJoin HavokStripCache FileFindCache LooseFileList ArchiveLooseCheck ArchiveNamesKeep
HeadCancelNoWait WavFill StreamCleanupNoWait EquipModelKeep MenuTextureKeep
CreatureAnimPreload PowerAttackAnimKeep EquipReloadOnce TextureLockSkip BodyTexturePreload
BodyTexturePremake FaceGenLoadOutside AnimationPauseBatch AnimationLazyAppend AnimationNameArena
SoundFileCache SoundReserve BirdPreload MusicAsync VoiceDecode TreeLodKeyIndex EnableChildIndex
""".split()


def settings(source, enabled):
    result = full_rate.profile(source, checked=True)
    route = result['Route']
    for key in ASSET_ROUTES:
        if key not in route:
            raise ValueError(f'missing asset route {key}')
        if not enabled:
            route[key] = '0'
        elif key == 'AssetOptimizer':
            route[key] = '1'
        elif key in ('MeshMerge', 'MeshTidy', 'MeshCollision', 'JoinBodies', 'HavokStripCache', 'StripJoin'):
            route[key] = '2'
        elif route[key] == '0':
            raise ValueError(f'disabled asset route {key}')
    return result


def generate(source, folder):
    profiles = [settings(source, state) for state in (False, True)]
    folder.mkdir()
    for name, profile in zip(('off', 'on'), profiles, strict=True):
        target = folder / name
        target.mkdir()
        with (target / 'OBNG.ini').open('x', newline='\n') as f:
            profile.write(f, space_around_delimiters=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    player = Path(__file__).resolve().parents[2] / 'plugin' / 'OBNG-player.ini'
    generate(player.read_text(), args.folder)
