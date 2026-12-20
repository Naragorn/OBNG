#!/usr/bin/env python3
"""Builds OBNG's own release archive, dist/OBNG-<version>.zip, laid out so that it extracts into Oblivion's Data
folder and installs as an ordinary Mod Organizer 2 mod:

  OBSE/Plugins/OBNG.dll           build-plugin/OBNG.dll (tools/build-plugin.sh --no-deploy)
  OBSE/Plugins/OBNG.ini           plugin/OBNG-player.ini, the player's settings
  OBSE/Plugins/OBNG-LICENSE.txt   the GPL-3.0, which travels with every copy

The version is plugin/VERSION's one line. Beside the archive: OBNG-<version>.map (the linker map, for reading an
OBNG.dll+offset of a report back to a function) and OBNG-<version>.sha256 (the DLL's and the archive's).
Refused: a DLL older than a source file, a player INI that compares or measures ([Shadow] or a [Probe] key on other
than the two kept on purpose), or one without the single pass OBVR asks for.

Usage: package.py [--tag -beta1] [--out dist]"""
import configparser
import hashlib
import os
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FILES = (('build-plugin/OBNG.dll', 'OBSE/Plugins/OBNG.dll'), ('plugin/OBNG-player.ini', 'OBSE/Plugins/OBNG.ini'), ('LICENSE', 'OBSE/Plugins/OBNG-LICENSE.txt'))
PROBES_KEPT = {'Lighting30Kinds', 'HangWatch'}  # routes and a watch under [Probe] by their first names
NEEDED = (('Route', 'StereoDraw', '1'), ('Route', 'StereoEyes', '2'))


def version_problem(text):
    return None if re.fullmatch(r'\d+\.\d+\.\d+', text.strip()) else f'plugin/VERSION is "{text.strip()}", not x.y.z'


def ini_problems(text):
    """What keeps a player INI out of a release."""
    ini = configparser.ConfigParser(strict=False, interpolation=None)
    ini.optionxform = str
    ini.read_string(text)
    problems = []
    for section, kept in (('Shadow', set()), ('Probe', PROBES_KEPT)):
        if ini.has_section(section):
            on = sorted(k for k, v in ini[section].items() if k not in kept and v.strip() not in ('0', ''))
            if on:
                problems.append(f'[{section}] is for development, on in the player INI: {", ".join(on)}')
    play_only = {'periodicallies', 'combatjoin', 'combatactive', 'combatlookup', 'combatstop'}
    for key, value in ini['Route'].items() if ini.has_section('Route') else ():
        if key.casefold() in play_only and value.strip() not in ('0', '1'):
            problems.append(f'[Route] {key} must be 0 or 1 for play')
    for section, key, value in NEEDED:
        if not ini.has_section(section) or ini[section].get(key, '').strip() != value:
            problems.append(f'[{section}] {key}={value} is missing (OBVR\'s single pass needs it)')
    return problems


def stale(dll_time, source_times):
    """The sources newer than the DLL, by name."""
    return sorted(name for name, time in source_times.items() if time > dll_time)


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    problems = []
    version_text = (ROOT / 'plugin/VERSION').read_text() if (ROOT / 'plugin/VERSION').exists() else ''
    problems += [p for p in [version_problem(version_text)] if p]
    for source, _ in FILES:
        if not (ROOT / source).is_file():
            problems.append(f'no {source}')
    if not problems:
        problems += ini_problems((ROOT / 'plugin/OBNG-player.ini').read_text())
        times = {str(p.relative_to(ROOT)): p.stat().st_mtime for folder in ('plugin/src', 'src') for p in (ROOT / folder).rglob('*') if p.is_file()}
        newer = stale((ROOT / FILES[0][0]).stat().st_mtime, times)
        if newer:
            problems.append(f'OBNG.dll is older than {len(newer)} source file(s) ({", ".join(newer[:3])}) - build first')
    if problems:
        sys.exit('not packed:\n  ' + '\n  '.join(problems))
    name = f'OBNG-{version_text.strip()}{opt("--tag", "")}'
    out = ROOT / opt('--out', 'dist')
    out.mkdir(exist_ok=True)
    archive = out / f'{name}.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for source, inside in FILES:
            z.write(ROOT / source, inside)
    map_file = ROOT / 'build-plugin/OBNG.map'
    if map_file.is_file():
        (out / f'{name}.map').write_bytes(map_file.read_bytes())
    sums = [f'{hashlib.sha256((ROOT / FILES[0][0]).read_bytes()).hexdigest()}  OBNG.dll', f'{hashlib.sha256(archive.read_bytes()).hexdigest()}  {archive.name}']
    (out / f'{name}.sha256').write_text('\n'.join(sums) + '\n')
    print(f'{archive.relative_to(ROOT)}: {os.path.getsize(archive)} bytes\n' + '\n'.join(sums))


if __name__ == '__main__':
    main()
