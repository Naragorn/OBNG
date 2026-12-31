"""Clock-aligned native timing. CPU Presents and eye submissions are different streams."""

from bisect import bisect_right
import csv
from itertools import pairwise
from math import ceil, isfinite
from statistics import fmean
from struct import Struct

from bench_plan import POWER, RATE

ROW = Struct('<Qqii')
CAPACITY = 131072


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def trace(path):
    data = path.read_bytes()
    require(len(data) == ROW.size * CAPACITY, f'{path.name}: truncated mapping')
    _, n, _, _ = ROW.unpack_from(data)
    require(0 < n < CAPACITY, f'{path.name}: invalid record count')
    rows = list(ROW.iter_unpack(memoryview(data)[ROW.size:(n+1)*ROW.size]))
    require(all(a[0] < b[0] for a, b in pairwise(rows)), f'{path.name}: clock reversal')
    if path.name == 'game.bin':
        require(all(r[1] in (0, 1, 2) for r in rows), 'invalid game state')
    else:
        require(all(b[1] == a[1]+1 for a, b in pairwise(rows)), f'{path.name}: missing id')
    return rows


def window(rows, start, end):
    # Attribute complete frame intervals to their ending timestamp. Do not
    # clip or drop a hitch across the beginning of a measurement window.
    i, j = (bisect_right(rows, t, key=lambda r: r[0]) for t in (start, end))
    require(i > 0 and j < len(rows) and j-i >= 3, 'insufficient frame coverage')
    return rows[i-1:j]


def describe(values):
    data = sorted(values)
    require(data and all(isfinite(x) and x >= 0 for x in data), 'bad metric')
    return dict(n=len(data), mean=fmean(data), p95=data[ceil(len(data)*.95)-1],
                p99=data[ceil(len(data)*.99)-1], worst=data[-1])


def frames(rows):
    dt = [(b[0]-a[0])*1e-6 for a, b in pairwise(rows)]
    result = describe(dt)
    require(result['mean'] > 0, 'zero duration')
    return dict(**result, fps=1000/result['mean'], span_s=sum(dt)/1000,
                over60=sum(ms > 1000/60 for ms in dt), over90=sum(ms > 1000/RATE for ms in dt))


def participation(rows):
    require(all(r[1] == 1 and r[2] <= r[3] for r in rows), 'paused, menu or unloaded world in sample')
    result = {}
    for key, index in (('targets', 2), ('combatants', 3)):
        counts = [r[index] for r in rows[1:]]
        require(min(counts) >= 0, 'negative combat count')
        result[key] = dict(min=min(counts), mean=fmean(counts), max=max(counts),
                           at_least_50=sum(n >= 50 for n in counts))
    return result


def read_host(run, start, end, *, battery=False):
    with (run/'host.csv').open() as f:
        rows = list(csv.DictReader(f))
    require(rows and len({r['pid'] for r in rows}) == 1, 'missing or mixed process')
    require(all(int(r['ac']) == int(not battery) and int(r['power1_cap']) == POWER for r in rows),
            'power source or cap changed')
    ticks = [int(r['tick'])*100 for r in rows]
    require(ticks[0] < start and ticks[-1] > end and
            all(0 < b-a < 3e9 for a, b in pairwise(ticks)), 'host sampling gap')
    return [(t, r) for t, r in zip(ticks, rows)]


def host_stats(rows, start, end):
    scope = [r for t, r in rows if start < t <= end]
    require(scope, 'missing host metrics')
    return {key: describe([int(r[key]) for r in scope])
            for key in ('VmRSS', 'VmHWM', 'VmSwap', 'gpu_busy_percent', 'mem_info_vram_used',
                        'mem_info_gtt_used', 'freq1_input', 'temp1_input', 'power1_average')}


def read_profiles(folder):
    with (folder/'FPSPhases.csv').open() as f:
        phases = [(round(float(r['t_ms'])*1e6), r) for r in csv.DictReader(f)]
    require(phases and all(a[0] < b[0] for a, b in pairwise(phases)), 'phase timestamp drift')
    # Vulkan rows can arrive later. Match the engine's frame identifier
    # rather than zipping CSV rows to the game loop or to stereo images.
    presents = trace(folder/'present.bin')
    gpu = {}
    with (folder/'VkProfile.csv').open() as f:
        for r in csv.DictReader(f):
            frame = int(r['frame'])
            require(frame not in gpu, 'duplicate Vulkan row')
            gpu[frame] = r
    return phases, presents, gpu


def profile_stats(profiles, start, end):
    phases, presents, gpu = profiles
    cpu = [r for t, r in phases if start < t <= end]
    ids = [r[1] for r in window(presents, start, end)[1:]]
    require(cpu and all(int(r['in_world']) == 1 for r in cpu), 'missing CPU phase coverage')
    require(all(i in gpu for i in ids), 'unmatched Present')
    vk = [gpu[i] for i in ids]
    require(all(float(r['gpu_ms']) > 0 and float(r['gpu_scene']) > 0 for r in vk),
            'missing GPU scene timestamps')
    return dict(cpu={k: describe([float(r[k]) for r in cpu]) for k in cpu[0] if k not in ('t_ms', 'in_world')},
                vk={k: describe([float(r[k]) for r in vk]) for k in vk[0] if k != 'frame'})
