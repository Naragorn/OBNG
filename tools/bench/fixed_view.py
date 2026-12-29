#!/usr/bin/env python3
"""Print a forest harness scenario with an explicit position before settling."""

import argparse
from pathlib import Path
import sys

BASE = Path(__file__).resolve().parents[1] / 'hand-scripts'
PLACEMENT = """console-at placed player.setpos x -108139
console-at placed player.setpos y -8618
console-at placed player.setpos z 7110
console-at placed player.setangle x 0
"""
YAW = 'console-at placed player.setangle z 258\n'
END = 'mark forest\nwait 38\nmark finish\nwait 20\n'


def once(text, key, value):
    if text.count(key) != 1:
        raise ValueError(f'expected exactly one {key!r}')
    return text.replace(key, value)


def fixed(source, single=False, eyes=False):
    if 'console-at placed player.setpos' in source:
        raise ValueError('scenario already places the player')
    text = once(source, YAW, PLACEMENT + YAW)
    if single:
        text = once(text, 'SinglePassStereo=0\n', 'SinglePassStereo=1\n')
    if eyes:
        start = text.index('ini Debug FrameClockTrace=1\n')
        stop = text.index('expect Performance: export\n') + len('expect Performance: export\n')
        block = text[start:stop]
        if not block or any(not line.startswith(('ini Debug FrameClockTrace=', 'ini Performance ',
                                                 'expect Performance: export')) for line in block.splitlines()):
            raise ValueError('cannot separate capture settings from scene')
        text = once(text, block, 'ini Debug EyeDump=1\nini Debug EyeDumpDivisor=1\nini Debug EyeDumpFrames=0\n')
        text = once(text, END, 'mark forest\nwait 9\nmark finish\nwait 3\n')
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--single', action='store_true', help='request single-pass stereo')
    parser.add_argument('--eyes', action='store_true', help='capture full eyes instead of timing')
    parser.add_argument('--flat', action='store_true', help='use the desktop control')
    args = parser.parse_args()
    if args.flat and (args.eyes or args.single):
        parser.error('desktop has no eyes')
    template = BASE / ('obng-woods-flat.txt' if args.flat else 'obng-woods-native.txt')
    sys.stdout.write(fixed(template.read_text(), args.single, args.eyes))


if __name__ == '__main__':
    main()
