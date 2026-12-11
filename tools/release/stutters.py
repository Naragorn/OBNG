#!/usr/bin/env python3
"""The stutters of the release's measuring runs, place by place: in each stretch charts.py counts (PLACES), the frames
of 20 / 33.3 / 50 ms or more and the longest one, for every run listed in artifacts/release/runs.txt. A stutter is a
frame of 33.3 ms or more (three beats at 90 Hz). VR runs by OBVR's capture (beats.py), flat ones by MangoHud's log.

Usage: stutters.py [--runs artifacts/release/runs.txt] [--times]      --times: when each stutter was, in the stretch"""
import importlib.util, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def rows_of(run, first, last, beats, mangohud):
    """(seconds into the stretch, frame ms) of the run's frames between the two marks, or None without the marks."""
    if os.path.isdir(os.path.join(run, 'mangohud')):
        marks, frames, start = mangohud.read_run(run)[:3]
        if first not in marks or last not in marks:
            return None
        return [(start + t - marks[first], ms) for t, ms in frames if marks[first] <= start + t <= marks[last]]
    marks, all_beats = beats.read_run(run)[:2]
    if first not in marks or last not in marks:
        return None
    return [((b['tick'] - marks[first]) / 1e7, b['beat']) for b in beats.between(all_beats, marks[first], marks[last])]


def main():
    args = sys.argv[1:]
    runs = args[args.index('--runs') + 1] if '--runs' in args else 'artifacts/release/runs.txt'
    charts, beats, mangohud = load('charts'), load('beats'), load('mangohud')
    for line in open(runs):
        parts = line.split()
        if len(parts) != 2 or not parts[0].startswith(('release-', 'flat-')) or parts[0].startswith('flat-film'):
            continue
        name, run = parts
        place = name.split('-')[1]
        if place not in charts.PLACES:
            continue
        for label, first, last in charts.PLACES[place][1]:
            rows = rows_of(run, first, last, beats, mangohud)
            if not rows:
                print(f'{name:28} {label:22} no frames between {first} and {last}')
                continue
            ms = [r[1] for r in rows]
            text = (f'{name:28} {label:22} {sum(ms) / 1000:5.1f} s, >=20 ms {sum(x >= 20 for x in ms):4}, '
                    f'>=33.3 ms {sum(x >= 33.3 for x in ms):4}, >=50 ms {sum(x >= 50 for x in ms):3}, longest {max(ms):6.1f} ms')
            if '--times' in args:
                text += '; at ' + ' '.join(f'{t:.1f}s({x:.0f})' for t, x in rows if x >= 33.3)
            print(text)


if __name__ == '__main__':
    main()
