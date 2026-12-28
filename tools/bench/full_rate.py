#!/usr/bin/env python3
"""Write a private OBNG.ini for a full-rate comparison to stdout."""

import argparse
import configparser
from pathlib import Path
import sys


def profile(source, *, checked=False, quiet=False):
    settings = configparser.ConfigParser(interpolation=None)
    settings.optionxform = str
    settings.read_string(source)
    route = settings['Route']
    # Preserve the original frequency of simulation, LOD, shadow, sound,
    # visibility and navigation work. Do not trade time across a grid move.
    for key in ('ActorFarEvery', 'ActorFarSeenEvery', 'ReferenceAnimEvery',
                'CellScriptList', 'CellListFarEvery', 'TreeUpdateEvery',
                'WaterReflectionEvery', 'ActorShadowEvery'):
        route[key] = '1'
    for key in ('ActorFarWhole', 'ActorViewRule', 'ActorViewHidden', 'CellAnimList',
                'OcclusionCull', 'PassListCull', 'SoundCommit', 'WanderSearch',
                'WanderGiveUp', 'WanderNearDelay', 'QuestTargetDefer', 'TaskEndBudget',
                'GridMovePauseAhead', 'LightAttachSpread', 'SoundAttachSpread'):
        route[key] = '0'
    # Keep the game's assets, distant lists, illumination and grass envelope.
    for key in ('LodLists', 'LodMerge', 'AssetOptimizer', 'MeshMerge',
                'MeshTidy', 'MeshCollision', 'JoinBodies', 'GrassCache', 'GrassChunkIndex'):
        route[key] = '0'
    if checked:
        # Keep the original loading animation. None of these routes
        # defers an update or changes a draw distance.
        route['LoadingBarWait'] = '0'
        for key in ('GrassSweep', 'GrassEmpty', 'GrassTerrain', 'AttachBoundReuse',
                    'BirdPreload', 'CellAnimPrefetch'):
            route[key] = '2'
        route['CellAnimPrefetchAlternate'] = '0'
    settings['Probe']['Lighting30Kinds'] = '0'
    settings['Fix']['GrassAllAround'] = settings['Fix']['GrassFade'] = '0'
    settings['Updates']['CheckForUpdates'] = '0'
    settings['Log']['SummaryTimer'] = '0' if quiet else '1'
    settings['Log']['SummaryEverySeconds'] = '10'
    return settings


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--checked', action='store_true', help='use the checked full-rate routes and unmodified loading bar')
    parser.add_argument('--quiet', action='store_true', help='leave the periodic summary thread off')
    args = parser.parse_args()
    player = Path(__file__).resolve().parents[2] / 'plugin' / 'OBNG-player.ini'
    profile(player.read_text(), checked=args.checked, quiet=args.quiet).write(
        sys.stdout, space_around_delimiters=False)
