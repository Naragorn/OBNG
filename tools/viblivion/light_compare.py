"""Frame cost of the light lists' walk against [Route] LightListIndex, from one fight that alternates them."""

import argparse
import re
from pathlib import Path
from statistics import mean

import beside
from step_perf import correlation


def parse(lines):
    """Return groups of four blocks (walk, index, index, walk) as (start, end, by index, removes, nodes walked)."""
    blocks = []
    for line in lines:
        if not line.startswith('LightAB '):
            continue
        index, start, end, routed, removes, walked = map(int, line.split()[1:])
        if index != len(blocks) or routed != (0, 1, 1, 0)[index % 4] or start >= end:
            raise ValueError(f'bad comparison block {line}')
        blocks.append((start / 1e7, end / 1e7, routed, removes, walked))
    return [blocks[i : i + 4] for i in range(0, len(blocks) - 3, 4)]


def cost(group):
    """Milliseconds a step the walk costs more than the index, nodes a step it walked, ms a step in both arms."""
    ms = [(end - start) * 1000 / 6 for start, end, _, _, _ in group]
    walk, index = (ms[0] + ms[3]) / 2, (ms[1] + ms[2]) / 2
    return walk - index, (group[0][4] + group[3][4]) / 12, walk, index


def show(folder):
    log = (folder / 'OBVR.log').read_text(errors='replace')
    marks = {m: int(t) / 1e7 for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)}
    lines = (folder / 'plugin-logs/OBNG.log').read_text(errors='replace').splitlines()
    found = beside.bursts((folder / 'mangohud/beside.txt').read_text().splitlines())
    groups = [
        g for g in parse(lines)
        if marks['wave50'] + 5 < g[0][0] and g[3][1] < marks['check50'] and not beside.disturbed(found, g[0][0], g[3][1])
    ]  # fmt: skip
    rows = sorted((cost(g) for g in groups), key=lambda r: r[1])
    print(f'{len(rows)} undisturbed groups, correlation of saving and nodes {correlation([r[1] for r in rows], [r[0] for r in rows]):.2f}')
    for low, high in ((0, 1000), (1000, 10000), (10000, 50000), (50000, 200000), (200000, 1 << 60)):
        part = [r for r in rows if low <= r[1] < high]
        if part:
            nodes, walk, index = (mean(r[i] for r in part) for i in (1, 2, 3))
            better = sum(r[0] > 0 for r in part)
            print(
                f'  {len(part):4d} groups at {nodes:9.0f} nodes a step: {walk:6.2f} -> {index:6.2f} ms, '
                f'saved {walk - index:+.2f}, better in {better}, slowest group {max(r[2] for r in part):.1f} -> {max(r[3] for r in part):.1f}'
            )


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    show(parser.parse_args().folder)
