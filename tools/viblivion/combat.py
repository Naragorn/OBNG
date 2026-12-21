"""Generate identical bandit waves for the flat Classic and native harnesses."""

from itertools import pairwise
from math import isfinite
from statistics import mean

COUNTS = (10, 25, 50, 100, 150)


def events(idle, stress=False, guards=False, sweep=False):
    setup = ['setgs fVanityModeAutoDelay 100000', 'cow Tamriel -27 -3']
    world = ['set gamehour to 12', 'set timescale to 0', 'fw 00038EEE', 'player.setangle z 0', 'sdt 6']
    if stress:
        world.append('setgs iNumberActorsInCombatPlayer 200')
    world.append('getgs iNumberActorsInCombatPlayer')
    if idle:
        world.append('tcai')
    yield 12, 'ready', setup
    yield 25, 'there', world
    last = 0
    for i, count in enumerate(COUNTS):
        at = 32 + 22 * i
        wave = []
        for j in range(0, count - last, 5):
            # Oblivion.esm ImperialLegionSoldier, class Guard. Keep the same total and positions.
            actor = '0018B118' if guards and count in (100, 150) and j == 0 else '00069AD1'
            wave.append(f'player.placeatme {actor} 5 {360 + j * 10} {j // 5 % 4}')
        yield at, f'wave{count}', wave
        yield at + 16, f'check{count}', ['tdt']
        yield at + 20, f'end{count}', ['tdt']
        last = count
    if sweep:
        yield 142, 'sweep', ['player.StopCombatAlarmOnActor']


def fifty(idle, hold=False):
    """Keep the original Gold Road setup. Measure participation independently."""
    setup = events(idle, stress=True)
    yield next(setup)
    yield next(setup)
    yield 32, 'wave50', [f'player.placeatme 00069AD1 5 {240 + (i // 4) * 70} {i % 4}' for i in range(10)]
    yield 88, 'turn', ['player.setangle z 180']
    if hold:
        yield 122, 'return50', ['player.setangle z 0']
        yield 139, 'reverse50', ['player.setangle z 180']
    yield 155 if hold else 103, 'check50', ['tdt']
    yield 158 if hold else 106, 'end50', ['tdt']


def classic(idle, stress=False, guards=False, sweep=False):
    return classic_plan(events(idle, stress, guards, sweep), 144)


def classic_plan(schedule, duration):
    lines = [
        'ini Render Enabled=0',
        'ini Render Stereo=none',
        'ini Render SinglePassStereo=0',
        'ini SelfCheck ShowPanel=0',
        'ini Hands Enabled=0',
        'console-at ready tgm',
        'console-at there CloseAllMenus',
        'expect HandScript: finished',
        'reject HandScript: WARNING',
    ]
    marks = []
    last = 0
    for t, mark, commands in schedule:
        lines.extend(f'console-at {mark} {cmd}' for cmd in commands)
        marks.extend([f'wait {t - last}', f'mark {mark}'])
        last = t
    return '\n'.join(lines + marks + [f'wait {duration - last}', ''])


def native(idle, stress=False, guards=False, sweep=False):
    return native_plan(events(idle, stress, guards, sweep))


def native_plan(schedule):
    lines = ['10:KeepRunning 1']
    for t, _, commands in schedule:
        lines.extend(f'{t}:{cmd}' for cmd in commands)
    return ';'.join(lines)


def scenario(mode):
    return mode == 'idle', mode in ('stress', 'guards', 'exits'), mode in ('guards', 'exits'), mode == 'exits'


def summary(rows, start, end):
    selected = [(t, ms, w) for t, ms, w in rows if start <= t < end]
    if not selected or selected[0][0] > start + 0.25 or selected[-1][0] < end - 0.25:
        raise ValueError('incomplete window')
    if any(w != 1 for _, _, w in selected):
        raise ValueError('paused or loading')
    if any(ms <= 0 or not isfinite(ms) for _, ms, _ in selected):
        raise ValueError('invalid frame time')
    if any(b[0] <= a[0] or abs((b[0] - a[0]) * 1000 - b[1]) > 50 for a, b in pairwise(selected)):
        raise ValueError('non-monotonic or missing frames')
    values = sorted(ms for _, ms, _ in selected)
    n = len(values)
    if abs(sum(values) / 1000 - (end - start)) > 0.25:
        raise ValueError('incomplete frame coverage')
    return (
        n,
        mean(values),
        values[int(0.95 * n)],
        values[int(0.99 * n)],
        values[-1],
        100 * sum(ms > 1000 / 90 for ms in values) / n,
    )


def shots():
    return ','.join(str(t + 2) for t, mark, _ in events(False) if mark.startswith('check'))


if __name__ == '__main__':
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('classic', 'native', 'shots'))
    parser.add_argument('mode', choices=('idle', 'default', 'stress', 'guards', 'exits', 'fifty', 'fifty-idle', 'fifty-hold'))
    args = parser.parse_args()
    if args.mode.startswith('fifty'):
        hold = args.mode == 'fifty-hold'
        schedule = fifty(args.mode == 'fifty-idle', hold)
        if args.engine == 'shots':
            print('31,47,72,87,102,121,138,154,157' if hold else '31,47,72,87,102,105')
        else:
            print(classic_plan(schedule, 160 if hold else 108) if args.engine == 'classic' else native_plan(schedule))
    elif args.engine == 'shots':
        print(shots())
    else:
        render = classic if args.engine == 'classic' else native
        print(render(*scenario(args.mode)))
