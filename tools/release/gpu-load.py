#!/usr/bin/env python3
"""The GPU's load beside a run, for the cost of a plugin that works on the GPU (FoliageAA, WaterAA). OBVR's GPU
timestamps read 0 under DXVK on this machine (every sample of gpu_samples.csv in obng-release-film-market
20261206-131657), so the load comes from nvidia-smi twice a second, each line stamped with the system's monotonic
clock. Under Proton the capture's ticks count that clock in 100 ns (derived 2026-12-06: a mark's tick / 1e7 against
time.monotonic() and the run's start time agreed to about a second; not checked closer).

Usage: gpu-load.py record OUT        until ended (SIGTERM, SIGINT): "<monotonic s> <load %> <MHz> <W>" a line
       gpu-load.py read OUT FROM TO  FROM, TO: capture ticks; the samples between them as JSON
As a module: stamp, parse, window."""
import json, signal, subprocess, sys, time

QUERY = ['nvidia-smi', '--query-gpu=utilization.gpu,clocks.gr,power.draw', '--format=csv,noheader,nounits', '-lms', '500']
TICKS_PER_SECOND = 1e7


def stamp(now, line):
    """One line of nvidia-smi ("37, 1275, 97.13") with the clock in front; None when a field is not a number."""
    parts = [p.strip() for p in line.split(',')]
    try:
        load, mhz, watt = int(parts[0]), int(parts[1]), float(parts[2])
    except (ValueError, IndexError):
        return None
    return f'{now:.3f} {load} {mhz} {watt}'


def parse(text):
    """The samples of a record file as (seconds, load, MHz, W); a broken line left out."""
    out = []
    for line in text.splitlines():
        parts = line.split()
        try:
            out.append((float(parts[0]), int(parts[1]), int(parts[2]), float(parts[3])))
        except (ValueError, IndexError):
            continue
    return out


def window(samples, from_tick, to_tick):
    """The samples between two capture ticks, the edges in: their count, mean and highest load, mean clock and power."""
    a, b = from_tick / TICKS_PER_SECOND, to_tick / TICKS_PER_SECOND
    inside = [s for s in samples if a <= s[0] <= b]
    if not inside:
        return {'samples': 0}
    n = len(inside)
    return {'samples': n, 'load_mean': round(sum(s[1] for s in inside) / n, 1), 'load_max': max(s[1] for s in inside),
            'mhz_mean': round(sum(s[2] for s in inside) / n, 1), 'watt_mean': round(sum(s[3] for s in inside) / n, 2)}


def record(path):
    child = subprocess.Popen(QUERY, stdout=subprocess.PIPE, text=True)

    def end(*_):
        child.terminate()
        sys.exit(0)
    signal.signal(signal.SIGTERM, end)
    signal.signal(signal.SIGINT, end)
    with open(path, 'w') as out:
        for line in child.stdout:
            stamped = stamp(time.monotonic(), line)
            if stamped:
                out.write(stamped + '\n')
                out.flush()


def main():
    if len(sys.argv) == 3 and sys.argv[1] == 'record':
        record(sys.argv[2])
    elif len(sys.argv) == 5 and sys.argv[1] == 'read':
        print(json.dumps(window(parse(open(sys.argv[2]).read()), float(sys.argv[3]), float(sys.argv[4]))))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
