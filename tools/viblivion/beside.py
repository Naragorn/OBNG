"""Record which processes use the CPU beside a measuring run, and find the frames they disturb.

A burst of a fifth of a second beside the game evicts its data from the shared L3 cache: the same work then takes up
to twice as long (knowledge/combat-tail.md). Averages over seconds hide it.
Usage: beside.py <out file> [seconds]     samples until the time is over or it is stopped"""

import os
import sys
import time

STEP = 0.1
# The game, what shows it, and this sampler with the harness's own waiting loop.
OWN = {'Main', 'Oblivion.exe', 'wineserver', 'gamescope-wl', 'python3'}
LIMIT = 0.4  # cores
REFILL = 0.15  # seconds after a burst until the cache holds the game's data again


def record(path, seconds):
    end, last = time.monotonic() + seconds, {}
    with open(path, 'w') as out:
        while time.monotonic() < end:
            now, rows = time.clock_gettime(time.CLOCK_MONOTONIC_RAW), []
            for pid in filter(str.isdigit, os.listdir('/proc')):
                try:
                    with open(f'/proc/{pid}/stat') as stat:
                        left, right = stat.read().rsplit(')', 1)
                except OSError:
                    continue
                part = right.split()
                used = int(part[11]) + int(part[12])
                # A process first seen in this sample spent all of its time beside the run.
                before = last.get(pid, 0 if last else used)
                if used > before:
                    rows.append(f'{pid}:{left.split("(", 1)[1].replace(" ", "_")}:{(used - before) * 10}')
                last[pid] = used
            out.write(f'{now} {" ".join(rows)}\n')
            out.flush()
            time.sleep(STEP)


def bursts(lines):
    """Return (start, end, {name: cores}) in seconds of the game's clock for every sample over the limit."""
    rows = [line.split() for line in lines if line.strip()]
    found = []
    for (before, *_), (now, *used) in zip(rows, rows[1:], strict=False):
        start, end = float(before), float(now)
        if not start < end:
            raise ValueError('bad sample times')
        cores = {}
        for item in used:
            name, ms = item.split(':', 1)[1].rsplit(':', 1)
            if name not in OWN:
                cores[name] = cores.get(name, 0) + int(ms) / 1000 / (end - start)
        if sum(cores.values()) > LIMIT:
            found.append((start, end, cores))
    return found


def disturbed(found, start, end):
    return any(start < b + REFILL and end > a for a, b, _ in found)


if __name__ == '__main__':
    try:
        record(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 1800)
    except KeyboardInterrupt:
        pass
