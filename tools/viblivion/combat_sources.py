"""Compare the two pinned source trees locally. No source text is exported."""

import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / 're/tes4decomp-public', '56de3ba927dd75906d71ccd655642c3d5af9066f'
FORK = ROOT.parent / 'viblivion', 'bb00a7d295f86ac406abb7b3680ed41965ed2f46'
FUNCTIONS = {
    'HighProcess': 'RunDetection DetectActor EnterCombat',
    'MiddleHighProcess': 'EnterCombat',
    'Actor': 'GetDisposition IsFleeing ShouldHelpInAFight StartCombat',
    'CombatController': 'IsActoraCombatTarget CheckAddAlly UpdatePeriodicItems',
    'AllSpectatorEvents': 'IsEventinSpectatorList GetActorsOnTeam AddEvent RemoveEvent',
    'SpectatorEvent': 'IsEventStillActive AddActorToEvent IsActorInEvent',
}
HEADERS = ('TESShared/BSSimpleList.h', 'TESShared/BSSimpleList.inl', 'Oblivion/AI/SpectatorPackage.h')


def definition(text, name):
    # These revisions use one-line definitions with both outer braces at column zero.
    pattern = rf'^[A-Za-z_][^\n]*?\b{re.escape(name)}\([^\n]*\n\{{\n.*?^\}}(?=\n|$)'
    matches = re.findall(pattern, text.replace('\r\n', '\n'), re.DOTALL | re.MULTILINE)
    if len(matches) != 1:
        raise ValueError(f'Expected one complete definition for {name}, got {len(matches)}')
    return matches[0]


def source(tree, path):
    repo, rev = tree
    data = subprocess.check_output(['git', '--no-lazy-fetch', '-C', repo, 'show', f'{rev}:src/{path}'])
    return data.decode('latin1').replace('\r\n', '\n')


def compare():
    for cls, methods in FUNCTIONS.items():
        filename = 'SpectatorPackage' if 'Spectator' in cls else cls
        a, b = [source(tree, f'Oblivion/AI/{filename}.cpp') for tree in (BASE, FORK)]
        for method in methods.split():
            name = f'{cls}::{method}'
            yield name, definition(a, name) == definition(b, name)
    for path in HEADERS:
        yield path, source(BASE, path) == source(FORK, path)


if __name__ == '__main__':
    for name, same in compare():
        print('same' if same else 'different', name)
