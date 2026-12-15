#!/usr/bin/env python3
"""Whether other work on the machine ran beside a measuring run: reads the run folder's machine-load.txt (the ten
second samples measure-fight.sh keeps) and names every process of 15 % of a core or more that is not the game's or
the harness's own (15 % or more). A build, an encode or another program's renderer beside a flight adds long frames to it
(2026-12-09, the flight round the Imperial City: 22 against 6 with ffmpeg and a compiler, 15 against 3 with a
compiler, 51 against 3 with Godot and ImageMagick).
Usage: foreign-load.py <run folder> [...]   exit 0 = disturbed (as machine-busy.py: 0 says yes), 1 = quiet"""
import os, re, sys

OWN = {'Main', 'warp', 'python3', 'gamescope-wl', 'gnome-shell', 'claude', 'ps', 'Xwayland', 'wineserver', 'steam', 'steamwebhelper',
       'pipewire', 'pipewire-pulse', 'wireplumber', 'winedevice.exe', 'services.exe', 'explorer.exe', 'pressure-vessel', 'srt-bwrap',
       'proton', 'magick', 'xalia.exe', 'jq', 'sh', 'bash', 'zsh', 'top', 'sleep', 'awk', 'grep', 'sed', 'cat', 'Oblivion.exe', 'obse_loader.exe'}
# magick is the harness's own: hand-script-run.py makes a picture at every mark with it.
LEAST = 15.0  # 40 until 2026-12-09: a browser's video stream at 21 % of a core beside the one flight of five with 7 stutters instead of 2


def foreign(run):
    found = {}
    path = os.path.join(run, 'machine-load.txt')
    if not os.path.exists(path):
        return None
    for line in open(path, errors='ignore'):
        m = re.match(r'(\S+) load \S+ \S+ \S+ \| (.*)', line)
        if not m:
            continue
        for part in m.group(2).split(';'):
            words = part.split()
            if len(words) < 2:
                continue
            try:
                cpu = float(words[0])
            except ValueError:
                continue
            name = ' '.join(words[1:])
            if cpu >= LEAST and name not in OWN and not name.startswith('kworker'):
                entry = found.setdefault(name, [0, 0.0, m.group(1)])
                entry[0] += 1
                entry[1] = max(entry[1], cpu)
    return found


def speed(run):
    """The run's power profile as tools/machine-speed.sh wrote it (runs since 2026-12-15), '' for an older run."""
    first = open(os.path.join(run, 'machine-load.txt'), errors='ignore').readline()
    m = re.match(r'speed profile=(\S+)', first)
    return f' (power profile {m.group(1)})' if m else ''


def main():
    disturbed = False
    for run in sys.argv[1:]:
        found = foreign(run)
        if found is None:
            print(f'{run}: no machine-load.txt')
            continue
        if found:
            disturbed = True
            print(f'{os.path.basename(run.rstrip("/"))}: disturbed - ' + ', '.join(
                f'{name} in {n} sample(s), up to {top:.0f} %, first {first}' for name, (n, top, first) in sorted(found.items(), key=lambda kv: -kv[1][1]))) + speed(run)
        else:
            print(f'{os.path.basename(run.rstrip("/"))}: quiet' + speed(run))
    sys.exit(0 if disturbed else 1)


if __name__ == '__main__':
    main()
