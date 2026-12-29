#!/usr/bin/env python3
"""Check the recorded controls of an exclusive original versus OBNG series."""

import argparse
from dataclasses import dataclass
import hashlib
from pathlib import Path
import re

import frames
import returns

PLUGIN = re.compile(r'^- plugin under test: (.+) \(([a-f0-9]{16})\) put into the slot\x27s plugin folder$', re.M)
LOADED = re.compile(r'^plugin .*[\\/]([^\\/]+\.dll) \(.+\) loaded correctly$', re.M | re.I)
MARK = re.compile(r'^HandScript: mark (\S+) .*?tick (\d+)\)', re.M)


@dataclass(frozen=True)
class Preset:
    digest: str
    overrides: tuple
    index: int


@dataclass(frozen=True)
class Controls:
    script: str
    save: str
    settings: tuple
    headset: str
    mode: str
    plugins: tuple
    order: tuple
    power: int


def plugins(summary, obse):
    listed = {}
    for path, digest in PLUGIN.findall(summary):
        name = re.split(r'[\\/]', path)[-1].lower()
        if name in listed:
            raise ValueError(f'duplicate plugin file {name}')
        listed[name] = digest
    if len(listed) != summary.count('- plugin under test:'):
        raise ValueError('bad plugin line')
    if not {'obvr.dll', 'obvr.ini'} <= listed.keys():
        raise ValueError('missing OBVR controls')
    order = [f.lower() for f in LOADED.findall(obse)]
    if sorted(order) != sorted(name for name in listed if name.endswith('.dll')):
        raise ValueError('xOBSE load list differs from the declared DLLs')
    dll, ini = listed.pop('obng.dll', None), listed.pop('obng.ini', None)
    if bool(dll) != bool(ini):
        raise ValueError('need both OBNG.dll and OBNG.ini for a routed run')
    overrides = tuple(re.findall(r"^- plugin setting: (.*) in the slot's OBNG\.ini$", summary, re.M))
    if overrides and not ini:
        raise ValueError('settings for missing OBNG.ini')
    preset = Preset(ini, overrides, order.index('obng.dll')) if ini else None
    return dll, preset, tuple(sorted(listed.items())), tuple(f for f in order if f != 'obng.dll')


def arena(data, marks, actors):
    line = data.strip()
    if not re.fullmatch(r'\w+=[0-9]+(?:[ \t]+\w+=[0-9]+)*', line):
        raise ValueError('malformed arena dispatch')
    tokens = [field.split('=') for field in line.split()]
    values = {k: int(v) for k, v in tokens}
    if len(values) != len(tokens) or values.get('status') != 6:
        raise ValueError('need a single successful arena dispatch')
    if not {'tick', 'expected'} <= values.keys():
        raise ValueError('arena log lacks the dispatch tick or expected count')
    if actors <= 0 or any(values.get(k) != actors for k in ('expected', 'found', 'sent', 'after')):
        raise ValueError('arena count differs from the requested fight')
    if not marks['wave50'] < values['tick'] < marks['opening50']:
        raise ValueError('arena task ran outside the opening')
    return values['tick']


def supply(file, marks, *, outside_gaps=None):
    limits = {'ready': min(marks.values()), 'done': max(marks.values())}
    rows = returns.observations(file, limits, outside_gaps=outside_gaps)
    samples = [r for r in rows if limits['ready'] <= r['tick'] <= limits['done']]
    if {r['ac'] for r in samples} != {'1'}:
        raise ValueError('missing AC power inside scenario')
    caps = {int(r['power1_cap']) for r in samples}
    if len(caps) != 1 or min(caps) <= 0:
        raise ValueError('missing or changed power limit')
    return caps.pop()


def unique(text, pattern):
    hits = re.findall(pattern, text, re.M)
    if len(hits) != 1:
        raise ValueError(f'expected one match for {pattern}')
    return hits[0]


def read(run, allow_missing_eyes, actors, *, outside_gaps=None):
    summary = (run / 'summary.md').read_text()
    script = (run / 'script.txt').read_bytes()
    log = (run / 'OBVR.log').read_text(errors='replace')
    logs = run / 'plugin-logs'
    mode = unique(log, r'^Config: Render\.Enabled=.*$')
    unique(summary, r'^- exclusive\b.*$')
    unique(summary, r'^- parallel: slot .*')
    unique(summary, r'^- no SteamVR: .*')
    if 'Render.Enabled=0 ' in mode:
        frames.check_run(summary, script.decode(), log, allow_missing_eyes)
        frames.screen(log, '1280x800')
    elif ('Render.Enabled=1 ' not in mode or not summary.splitlines()[0].endswith(' - PASS')
          or 'Problems:' in summary or 'HandScript: finished' not in log or 'HandScript: WARNING' in log):
        raise ValueError('failed VR run, missing completion or warning')
    headset = unique(summary, r'^- stand-in headset: (.*)$')
    game = unique(summary, r'^- game setting: (.*)$')
    overrides = tuple(item for item in re.findall(r'^- plugin setting: (.*)$', summary, re.M)
                      if not item.endswith(" in the slot's OBNG.ini"))
    save = unique(log, r'^HandScript: asked the main menu.*"load ([^"]+)" .*taken\)$')
    dll, ini, common, order = plugins(summary, (logs / 'obse.log').read_text(errors='replace'))
    if (logs / 'OBNG.log').is_file() != bool(dll):
        raise ValueError('unexpected or missing OBNG log')
    hits = MARK.findall(log)
    marks = {name: int(t) for name, t in hits}
    if not marks or len(marks) != len(hits) or list(marks.values()) != sorted(set(marks.values())):
        raise ValueError('missing, duplicate or unordered marks')
    if actors is not None:
        if 'obngarena.dll' not in order:
            raise ValueError('no loaded arena fixture')
        arena((logs / 'OBNGArena.log').read_text(), marks, actors)
    with (run.parent.parent / 'host.csv').open() as f:
        cap = supply(f, marks, outside_gaps=outside_gaps)
    settings = game, overrides, tuple(marks)
    return dll, ini, Controls(hashlib.sha256(script).hexdigest(), save, settings, headset, mode, common, order, cap)


def validate(rows, presets=None):
    if len(rows) not in (2, 3, 4, 6):
        raise ValueError('use A B, A B C or one of these followed by its reverse')
    if any(c != rows[0][2] for _, _, c in rows):
        changed = [key for key, value in vars(rows[0][2]).items()
                   if any(getattr(c, key) != value for _, _, c in rows)]
        raise ValueError(f'different controls {changed}')
    if len(rows) > 3:
        if rows != rows[::-1]:
            raise ValueError('runs do not repeat in reverse order')
        rows = rows[:len(rows)//2]
    if rows[0][:2] != (None, None):
        raise ValueError('first run must be the game without OBNG')
    if presets is not None:
        if len(rows) != 3 or len(presets) != 2 or presets[0] == presets[1]:
            raise ValueError('need the original and two distinct presets')
        (b, off, _), (c, on, _) = rows[1:]
        if not b or b != c or not off or not on:
            raise ValueError('need the same OBNG build for both presets')
        if off.overrides or on.overrides or off.index != on.index:
            raise ValueError('unexpected preset overrides or different load order')
        if [off.digest, on.digest] != list(presets):
            raise ValueError('preset digest or order differs')
        return
    if len({dll for dll, _, _ in rows}) != len(rows):
        raise ValueError('need distinct builds')
    if len({ini for _, ini, _ in rows[1:]}) != 1:
        raise ValueError('different OBNG settings or load order')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', type=Path, nargs='+')
    parser.add_argument('--actors', type=int, help='also validate the one-time arena dispatch')
    parser.add_argument('--allow-missing-eyes', action='store_true')
    parser.add_argument('--presets', nargs=2, type=Path, metavar=('B', 'C'),
                        help='compare two explicit INIs on the same OBNG build, without overrides')
    args = parser.parse_args()
    try:
        if len({p.resolve() for p in args.runs}) != len(args.runs):
            raise ValueError('reused a run')
        rows, failures = [], []
        for path in args.runs:
            try:
                gaps = []
                row = read(path, args.allow_missing_eyes, args.actors, outside_gaps=gaps)
                failures.extend(f'{path.name} {gap}' for gap in gaps)
            except (OSError, KeyError, ValueError) as err:
                raise ValueError(f'{path.name} {err}') from err
            print(path.name, row[0] or 'original', row[1] or '-')
            rows.append(row)
        presets = None
        if args.presets:
            presets = [hashlib.sha256(path.read_bytes()).hexdigest()[:16] for path in args.presets]
        validate(rows, presets)
        if failures:
            raise ValueError('controls agree only between marks, full host trace failed\n' +
                             '\n'.join(failures))
    except (OSError, KeyError, ValueError) as err:
        parser.error(str(err))
    c = rows[0][2]
    print('Recorded controls agree', c.script[:16], c.save, c.headset, f'{c.power/1e6:g} W')
    print('Common plugin files', c.plugins, 'load order', c.order)


if __name__ == '__main__':
    main()
