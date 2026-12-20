"""Correlate Classic creation sites with observed commands, clone sources and names."""

import argparse
import sys
from collections import Counter, defaultdict
from pathlib import Path

import combat_actors as actors
import combat_report as report
import combat_scene as scene

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 're' / 'moo'))
import audit


class Evidence:
    def __init__(self):
        self.names = defaultdict(set)
        self.placements = defaultdict(set)
        self.copies = defaultdict(set)
        self.cloners = defaultdict(set)
        self.starts = Counter()
        self.orders = defaultdict(list)
        self.contexts = defaultdict(list)
        self.enclosed = []


def collect(lines):
    evidence = Evidence()
    pending = None
    for line in lines:
        if line.startswith('CombatSeed '):
            if pending is not None:
                raise ValueError('missing seed context')
            _, path, first, _, second, _, _ = line.split()
            pending = path, first, second
        elif line.startswith('CombatContext '):
            _, first, second, script, _, command, caller = line.split()
            if pending is None or pending[1:] != (first, second):
                raise ValueError('seed context does not match')
            if pending[0] == 'combat':
                evidence.contexts[int(first, 16)].append(tuple(int(x, 16) for x in (script, command, caller)))
                if int(command, 16):
                    evidence.enclosed.append(tuple(int(x, 16) for x in (command, caller, first, second)))
            pending = None
        elif line.startswith('CombatPlace '):
            _, ref, script, _, _ = line.split()
            evidence.placements[int(ref, 16)].add(int(script, 16))
        elif line.startswith('CombatCopy '):
            _, dst, src, script = line.split()
            if dst != '00000000':
                evidence.copies[int(dst, 16)].add(int(src, 16))
                evidence.cloners[int(dst, 16)].add(int(script, 16))
        elif line.startswith('CombatStart '):
            _, script, caller, _ = line.split()
            evidence.starts[int(script, 16)] += 1
            ref = int(caller, 16)
            evidence.orders[ref].append((int(script, 16), len(evidence.contexts[ref])))
        elif line.startswith('CombatName '):
            _, ref, _, _, *name = line.split(maxsplit=4)
            evidence.names[int(ref, 16)].add(name[0] if name else '?')
    if pending is not None:
        raise ValueError('truncated context')
    return evidence


def label(form, slot, names):
    key = form & 0xFFFFFF
    if form >> 24 == slot and key in names:
        return f'{form:08X}/{names[key]}'
    return f'{form:08X}'


def editor_ids(esp):
    names = {}
    for _, form, body in audit.records(esp.read_bytes()):
        if form >> 24 == 1:  # Maskar has one master, Oblivion.esm
            for key, value in audit.fields(body):
                if key == b'EDID':
                    names[form & 0xFFFFFF] = value.rstrip(b'\0').decode('latin1')
                    break
    return names


def role(data, actor, slot, walkers=None):
    if walkers is not None and walkers == slot:
        raise ValueError('conflicting mod slots')
    if not actor.base:
        return 'unknown'
    if actor.base >> 24 != 255:
        return actors.group(actor, walkers, slot)
    if slot is None or data.placements[actor.ref] != {slot << 24 | 0x2433EE}:
        return 'unknown'
    if data.cloners[actor.base] == {slot << 24 | 0x48D4F8}:
        return 'adventurer'
    if data.cloners[actor.base] == {slot << 24 | 0x23281B}:
        return 'wanted'
    return 'unknown'


def summarize(folder, esp):
    list(report.classic_windows(folder, 'stress'))
    logs = folder / 'plugin-logs'
    load_log = (logs / 'OblivionWalkers.log').read_text(errors='replace')
    slot, walkers = actors.moo_id(load_log), actors.walkers_id(load_log)
    lines = (logs / 'OBNG.log').read_text(errors='replace').splitlines()
    if 'CombatScripts runner=1 start=1 place=1 npc=1 creature=1' not in lines:
        raise ValueError('incomplete script probe')
    data = collect(lines)
    stats = scene.aggregate(lines)
    seeds = actors.parse(lines, {key: (stats[key]['new'], stats[key]['old1']) for key in ('combat', 'detect')})
    names = editor_ids(esp)

    def show(items):
        return [label(x, slot, names) for x in sorted(items)]

    print('StartCombat calls', [(label(x, slot, names), n) for x, n in data.starts.most_common(12)])
    print(
        'Placements by script',
        [
            (label(x, slot, names), n)
            for x, n in Counter(s for entries in data.placements.values() for s in entries).most_common(10)
        ],
    )
    print(
        'Combat contexts',
        Counter((s, c, bool(owner)) for entries in data.contexts.values() for s, c, owner in entries).most_common(12),
    )
    for command, caller, first, second in data.enclosed:
        print('during StartCombat', label(command, slot, names), f'caller {caller:08X} pair {first:08X} {second:08X}')
    rows = [r for r in seeds if r.path == 'combat']
    pairs = Counter((role(data, r.first, slot, walkers), role(data, r.second, slot, walkers)) for r in rows)
    print('entrant and target origins', pairs)
    print('pairs involving MOO', sum(n for pair, n in pairs.items() if set(pair) & {'MOO', 'adventurer', 'wanted'}))
    targets = defaultdict(Counter)
    for r in rows:
        targets[r.first][role(data, r.second, slot, walkers)] += 1
    print('Starts per caller are listed with the number of earlier combat-entry seeds for that caller.')
    for actor, n, prior, distinct in actors.entrants(rows):
        if n < 2 and actor.base >> 24 != 255:
            continue
        print(
            f'{actor.ref:08X}',
            label(actor.base, slot, names),
            sorted(data.names[actor.ref]),
            n,
            prior,
            distinct,
            'placed',
            show(data.placements[actor.ref]),
            'copied',
            show(data.copies[actor.base]),
            'cloned by',
            show(data.cloners[actor.base]),
            'against',
            dict(targets[actor]),
            'orders',
            [(label(script, slot, names), before) for script, before in data.orders[actor.ref]],
        )


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('esp', type=Path)
    args = parser.parse_args()
    summarize(args.folder, args.esp)
