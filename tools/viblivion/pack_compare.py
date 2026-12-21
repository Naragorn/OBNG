"""Compare equivalent layouts with same-handle reuse within one fifty-hold fight."""

import argparse
from pathlib import Path
from statistics import mean
from typing import NamedTuple

import combat_fifty as fifty
import render_report


class Block(NamedTuple):
    start: float
    warm: float
    end: float
    mode: int
    hits: int


def parse(lines):
    blocks = []
    for line in lines:
        if not line.startswith('PackAB '):
            continue
        index, start, warm, end, mode, hits = map(int, line.split()[1:])
        if index != len(blocks) or mode != (0, 1, 1, 0)[index % 4] or hits < 0 or (not mode and hits):
            raise ValueError(f'bad comparison order or count {line}')
        if not start < warm < end or (blocks and blocks[-1].end != start / 1e7):
            raise ValueError(f'bad comparison interval {line}')
        blocks.append(Block(start / 1e7, warm / 1e7, end / 1e7, mode, hits))
    if len(blocks) < 4:
        raise ValueError('no complete comparison')
    return [blocks[i : i + 4] for i in range(0, len(blocks) - 3, 4)]


def match(groups, spans, start, end):
    return [
        group
        for group in groups
        if any(max(start, a) <= group[0].start and group[-1].end <= min(end, b) for a, b in spans)
    ]


def measure(groups, frames, mode):
    blocks = [b for group in groups for b in group if b.mode == mode]
    samples = []
    for b in blocks:
        # Skip the transition step. Use only frames entirely inside the remaining 11 steps.
        values = fifty.frame_values(frames, b.warm, b.end)
        if not 9 <= len(values) <= 12:
            raise ValueError(f'bad frame coverage at {b.start}')
        samples.extend(values)
    return fifty.summary(samples) | {
        'step_all': mean((b.end - b.start) * 1000 / 12 for b in blocks),
        'hits': mean(b.hits / 12 for b in blocks),
    }


def show(folder):
    marks, frames, counts, lines = render_report.classic(folder)
    groups = parse(lines)
    spans = fifty.exact_spans(counts)
    # One second for each turn to settle. Stop before the debug display.
    for name, a, b in [('0', 'return50', 'reverse50'), ('180', 'reverse50', 'check50')]:
        selected = match(groups, spans, marks[a] + 1, marks[b])
        print(f'{name} degrees, {len(selected)} complete groups at 50')
        if not selected:
            continue
        for group in selected:
            print(f'{group[0].start:.6f}..{group[-1].end:.6f}')
        before, after = [measure(selected, frames, mode) for mode in (0, 1)]
        if not after['hits']:
            raise ValueError('no layout reuse')
        for label, stats in [('original', before), ('candidate', after)]:
            print(label, ' '.join(f'{key}={value:.3f}' for key, value in stats.items()))
        print(
            f'saved {before["mean"] - after["mean"]:.3f} ms, FPS {1000 / before["mean"]:.2f} -> {1000 / after["mean"]:.2f}'
        )


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    show(parser.parse_args().folder)
