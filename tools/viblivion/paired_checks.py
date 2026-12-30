"""Verify the executed script, settled camera and actual thread startup."""

import re
from math import floor

import bench_plan as plan
from bench_frames import require
from paired_plan import LOCATIONS, QUIT, events


def render_thread(log, options):
    require(options in ('RenderThread=0', 'RenderThread=1'), 'unexpected render options')
    enabled = int(options[-1])
    require(log.count(f'opt RenderThread {enabled}: set') == 1, 'render option not applied')
    starts = re.findall(r'RT: render thread start (-?\d+)', log)
    require(starts == (['0'] if enabled else []), 'render thread startup mismatch')


def position(tag, xyz, cell=None):
    target = LOCATIONS[tag.removesuffix('end')]
    require(len(xyz) == 3 and all(abs(x-y) <= tol for x, y, tol in zip(xyz, target, (4, 4, 32))),
            f'{tag} player moved: {xyz} vs {target}')
    if cell is not None:
        require(cell == tuple(floor(x/4096) for x in target[:2]), f'{tag} wrong cell')


def native_script(log):
    require('Compiled script not saved!' not in log and 'Expected end of line' not in log and
            'timed out' not in log and 'god mode on' in log, 'console error or timeout')
    require(f"load '{plan.SAVE}': started" in log, 'missing load')
    lines = [line.split(' ', 1) for line in log.splitlines() if re.match(r'^\d+\.\d+ ', line)]
    origin, = [float(t) for t, msg in lines if msg == 'in world']
    quit_time, = [float(t) for t, msg in lines if msg == 'quit']
    require(-.01 <= quit_time-origin-QUIT <= 2, 'missing timed quit')
    expected = [(s, tag, cmd) for s, tag, cmds in events(True) for cmd in cmds]
    dispatched = [(i, float(t)-origin, msg[9:]) for i, (t, msg) in enumerate(lines) if msg.startswith('console: ')]
    anchors = {}
    for (i, delta, text), (target, tag, cmd) in zip(dispatched, expected, strict=True):
        require(cmd == text and -.01 <= delta-target <= (6 if cmd.startswith(('cow ', 'coc ')) else 2),
                f'wrong or late dispatch {cmd} at {delta:.3f}')
        if cmd == 'Heading 0':
            match = re.fullmatch(r'player at (-?\d+) (-?\d+) (-?\d+) \(cell (-?\d+),(-?\d+)\) heading 0',
                                 lines[i-1][1])
            require(match, 'missing heading')
            point = tuple(map(int, match.groups()))
            position(tag, point[:3], point[3:])
            anchors[tag] = point[:3]
    require(re.findall(r'con: set global >> (\d+\.\d+)', log) == ['12.00', '0.00']*2, 'world clock')
    return round(origin*1e9), anchors


def classic_script(log):
    parts = re.split(r'HandScript: mark (\S+) .*?tick (\d+)\)', log)
    records = list(zip(parts[1::3], parts[2::3], parts[3::3]))
    require([tag for tag, _, _ in records] == [tag for _, tag, _ in events(False)], 'mark order')
    commands = re.findall(r'HandScript: console "(.*?)" handed to the game', log)
    require(commands == [cmd for _, _, group in events(False) for cmd in group], 'console dispatch')
    positions, marks, bounds = {}, {}, {}
    for tag, tick, block in records:
        marks[tag] = int(tick)*100
        if tag.removesuffix('end') in LOCATIONS:
            match = re.search(r'RoomFollow: at the mark - .*?the feet at ([-.\d]+) ([-.\d]+) ([-.\d]+)', block)
            require(match, 'missing player position')
            positions[tag] = tuple(map(float, match.groups()))
            position(tag, positions[tag])
            facing = re.search(r'Free aim: at the mark - off; the view turned ([-.\d]+) tilted ([-.\d]+)', block)
            require(facing and all(abs(float(v)) <= .1 for v in facing.groups()), 'unexpected view angle')
    for name in LOCATIONS:
        start = marks[name]+4*10**9
        end = start+12*10**9
        require(end < marks[name+'end'], 'overlapping marks')
        bounds[name] = (start, end)
    return bounds, positions
