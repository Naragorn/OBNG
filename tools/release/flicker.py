#!/usr/bin/env python3
"""How much a filmed picture changes from one frame to the next, a band of rows each: the flicker the release films of
WaterAA and FoliageAA show, as a number. The film is a run's rec-<mark>.mp4 (the harness's --record, the scenario's
crop); every frame is read as grey (0-255) and the mean absolute change between neighbouring frames is taken per band.
With the head still, land changes by almost nothing (the encode's noise), so what a band adds over that is the flicker.

Usage: flicker.py <run folder> [--mark film] [--from 0] [--to 8] [--size 960x802] <name>=<first row>-<row after last> ...
  e.g. flicker.py <run> --to 8 far-water=250-450 near-water=550-800 land=0-200
As a module: parse_band, change. Needs ffmpeg and numpy."""
import subprocess, sys
import numpy as np


def parse_band(text):
    """'far=250-450' -> ('far', 250, 450); None when it is not a band of at least one row."""
    try:
        name, rows = text.split('=')
        first, after = (int(v) for v in rows.split('-'))
    except ValueError:
        return None
    return (name, first, after) if name and 0 <= first < after else None


def change(frames, bands):
    """frames: (n, rows, columns) grey; bands: (name, first row, row after the last). The mean absolute change from
    each frame to the next in each band, {} with fewer than two frames."""
    if len(frames) < 2:
        return {}
    steps = np.abs(np.diff(frames, axis=0))
    return {name: round(float(steps[:, first:after].mean()), 3) for name, first, after in bands}


def read(path, start, end, width, height):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-ss', str(start), '-i', path, '-t', str(end - start), '-f', 'rawvideo',
                          '-pix_fmt', 'gray', '-'], capture_output=True, check=True).stdout
    n = len(raw) // (width * height)
    return np.frombuffer(raw[:n * width * height], np.uint8).reshape(n, height, width).astype(np.float32)


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)

    def opt(flag, default):
        if flag in args:
            k = args.index(flag)
            value = args[k + 1]
            del args[k:k + 2]
            return value
        return default
    mark, start, end = opt('--mark', 'film'), float(opt('--from', '0')), float(opt('--to', '8'))
    width, height = (int(v) for v in opt('--size', '960x802').split('x'))
    run, bands = args[0], [parse_band(a) for a in args[1:]]
    if not bands or None in bands:
        sys.exit('bands as name=first-after, e.g. far-water=250-450')
    frames = read(f'{run}/rec-{mark}.mp4', start, end, width, height)
    print(len(frames), 'frames;', '; '.join(f'{k} {v}' for k, v in change(frames, bands).items()))


if __name__ == '__main__':
    main()
