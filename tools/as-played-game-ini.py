#!/usr/bin/env python3
"""The keys of Oblivion.ini in which the Linux game differs from the Windows game Nadi plays, as Section:Key=Value
with the Windows values, one line - for tools/with-game-ini.sh, so that a measuring run draws what the played game
draws. Found 2026-11-30: the Windows game had the view distance sliders at their top ([LOD] fLODFadeOutMult* 15
against 5 / 2 / 5) and the grass out to 8000, and Anvil's harbour drew 2 000 - 3 300 draws a pass there against
830 - 1 450 in the Linux runs "as played".

Left out: what names the machine or the session and draws nothing (the video device's identifier, the screenshot
index, the archive list, the audio, gameplay and control sections).

Usage: as-played-game-ini.py [--windows <Oblivion.ini>] [--linux <Oblivion.ini>] [--list]   (--list: one key a line with both values)"""
import os, sys


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


WINDOWS = opt('--windows', '/run/media/nadi/Programs/Users/Nadi/Documents/My Games/Oblivion/Oblivion.ini')
LINUX = opt('--linux', os.path.expanduser('~/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser/Documents/My Games/Oblivion/Oblivion.ini'))
SKIP_SECTIONS = {'audio', 'gameplay', 'controls', 'archive', 'interface', 'messages', 'savegame', 'loading'}
SKIP_KEYS = ('uvideodeviceidentifierpart', 'iscreenshotindex', 'iadapter', 'isize w', 'isize h', 'bfull screen')


def read(path):
    keys, section = {}, ''
    for line in open(path, errors='replace'):
        line = line.strip()
        if line.startswith('['):
            section = line.strip('[]')
        elif '=' in line and not line.startswith(';'):
            key, value = line.split('=', 1)
            keys[(section.lower(), key.strip().lower())] = (section, key.strip(), value.strip())
    return keys


def same(a, b):
    try:
        return float(a) == float(b)
    except ValueError:
        return a.lower() == b.lower()


def differing(windows, linux):
    out = []
    for key in sorted(windows):
        section, name, value = windows[key]
        if key[0] in SKIP_SECTIONS or key[1].startswith(SKIP_KEYS) or key not in linux or same(value, linux[key][2]):
            continue
        out.append((section, name, value, linux[key][2]))
    return out


if __name__ == '__main__':
    rows = differing(read(WINDOWS), read(LINUX))
    if '--list' in sys.argv:
        for section, name, value, other in rows:
            print(f"[{section}] {name}: Windows {value}, Linux {other}")
    else:
        print(' '.join(f"{section}:{name}={value}" for section, name, value, _ in rows))
