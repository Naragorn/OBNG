"""Trace who seeded each new combat event, using Classic form IDs, never pointers."""

import argparse
import re
from collections import Counter
from pathlib import Path
from typing import NamedTuple

import combat_report as report
import combat_scene as scene


class Actor(NamedTuple):
    ref: int
    base: int


class Seed(NamedTuple):
    path: str
    first: Actor
    second: Actor
    overlap: bool


def walkers_id(log):
    ids = {int(hex_id, 16) for hex_id in re.findall(r'Walkers: OblivionWalkers\.esp is at ([0-9A-F]{2})000000\b', log)}
    if len(ids) > 1 or ids.intersection({0, 255}):
        raise ValueError('ambiguous Walkers load slot')
    return next(iter(ids), None)


def group(actor, walkers):
    if actor.ref == 0x14:
        return 'player'
    if not actor.base:
        return 'unknown'
    if actor.base == 0x69AD1:
        return 'bandit'
    slot = actor.base >> 24
    if slot == 255:
        return 'dynamic'
    if slot == walkers:
        return 'Walkers'
    return f'plugin-{slot:02X}'


def parse(lines, expected):
    rows = []
    for line in lines:
        if not line.startswith('CombatSeed '):
            continue
        _, path, ref1, base1, ref2, base2, overlap = line.split()
        ids = [ref1, base1, ref2, base2]
        if path not in expected or overlap not in ('0', '1') or not all(re.fullmatch('[0-9A-F]{8}', s) for s in ids):
            raise ValueError('invalid combat pair')
        a, b, c, d = (int(s, 16) for s in ids)
        rows.append(Seed(path, Actor(a, b), Actor(c, d), overlap == '1'))
    for path, totals in expected.items():
        subset = [r for r in rows if r.path == path]
        if (len(subset), sum(r.overlap for r in subset)) != totals:
            raise ValueError(f'pair trace does not cover {path}')
    if not rows:
        raise ValueError('missing combat pairs')
    return rows


def summarize(folder):
    list(report.classic_windows(folder, 'stress'))
    logs = folder / 'plugin-logs'
    lines = (logs / 'OBNG.log').read_text(errors='replace').splitlines()
    stats = scene.aggregate(lines)
    expected = {key: (stats[key]['new'], stats[key]['old1']) for key in ('combat', 'detect')}
    rows = parse(lines, expected)
    walkers = walkers_id((logs / 'OblivionWalkers.log').read_text(errors='replace'))
    print('Walkers slot', f'{walkers:02X}' if walkers is not None else 'unresolved')
    for path in expected:
        subset = [r for r in rows if r.path == path]
        by_pair = Counter((group(r.first, walkers), group(r.second, walkers)) for r in subset)
        repeat = Counter((group(r.first, walkers), group(r.second, walkers)) for r in subset if r.overlap)
        print(path, 'created, first actor already elsewhere')
        for pair, n in by_pair.most_common():
            print(*pair, n, repeat[pair])
        for side in ('first', 'second'):
            bases = Counter(f'{getattr(r, side).base:08X}' for r in subset)
            print(side, 'base forms', bases.most_common(5))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
