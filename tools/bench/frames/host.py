#!/usr/bin/env python3
"""Sample the game process in one new, exclusive Linux harness slot once a second."""

from contextlib import nullcontext
import csv
from pathlib import Path, PureWindowsPath
import re
import subprocess
import sys
import time

SLOTS = Path.home() / '.local/share/obvr-harness'
GPU = Path('/sys/class/drm/card0/device')
MEMORY = ('VmRSS', 'RssAnon', 'VmHWM', 'VmSwap')
DEVICE = ('gpu_busy_percent', 'mem_info_vram_used', 'mem_info_gtt_used')
HWMON = ('freq1_input', 'temp1_input', 'power1_average', 'power1_cap')
HEADER = ('tick', 'pid', *MEMORY, 'cpu_ticks', 'io_read_bytes', *DEVICE, 'ac', *HWMON)


def game(root, slots=SLOTS):
    runs = list(root.glob('*/*-slot*'))
    if len(runs) > 1:
        raise ValueError('several runs in one artifact root')
    if not runs:
        return None
    match = re.fullmatch(r'\d{8}-\d{6}-slot(\d+)', runs[0].name)
    if not match:
        raise ValueError('unknown harness slot')
    return slots / f'slot-{match[1]}' / 'game'


def locate(directory, processes=Path('/proc')):
    if directory is None:
        return None
    for p in processes.glob('[0-9]*'):
        try:
            if (p / 'cwd').readlink() != directory:
                continue
            command = (p / 'cmdline').read_bytes().split(b'\0', 1)[0].decode(errors='replace')
            if PureWindowsPath(command).name.lower() == 'oblivion.exe':
                return p
        except (FileNotFoundError, PermissionError, ProcessLookupError):
            continue  # Exited or another user's process.
    return None


def metric(path):
    try:
        return int(path.read_text().strip())
    except (FileNotFoundError, PermissionError):
        return ''  # Optional system-wide values.


def sensors(gpu=GPU):
    # Different hwmon drivers reuse the same numeric channel names.
    for folder in (gpu / 'hwmon').glob('hwmon*'):
        try:
            if (folder / 'name').read_text().strip() == 'amdgpu':
                return folder
        except (FileNotFoundError, PermissionError):
            continue
    return None


def sample(p, gpu=GPU, ac=Path('/sys/class/power_supply/ACAD/online'), monitor=None):
    status = (p / 'status').read_text()
    fields = (p / 'stat').read_text().rsplit(')', 1)[1].split()
    if fields[0] in ('Z', 'X'):
        return None
    # During exit a game can lose its address space before becoming a
    # zombie. /proc/pid/stat starts here at field 3. Check both vsize
    # and rss (23 and 24), without accepting partial live telemetry.
    if fields[20:22] == ['0', '0'] and not any(k+':' in status for k in MEMORY):
        return None
    io = (p / 'io').read_text()
    values = dict(re.findall(r'^(\w+):\s+(\d+)', status + '\n' + io, re.M))
    return (time.monotonic_ns() // 100, p.name, *(int(values[k]) for k in MEMORY),
            int(fields[11]) + int(fields[12]), int(values['read_bytes']),
            *(metric(gpu / k) for k in DEVICE), metric(ac),
            *(metric(monitor / k) if monitor else '' for k in HWMON))


def observe(proc, root, output, snapshots=None):
    table = csv.writer(output)
    table.writerow(HEADER)
    monitor = sensors()
    slot = process = None
    while proc.poll() is None:
        slot = slot or game(root)
        process = process or locate(slot)
        if process:
            try:
                if (process / 'cwd').readlink() != slot:
                    break
                row = sample(process, monitor=monitor)
            except (FileNotFoundError, ProcessLookupError):
                break
            if row is None:
                break
            if snapshots:
                snapshots.capture(slot, process, row[0])
            table.writerow(row)
            output.flush()
        try:
            proc.wait(timeout=1)
        except subprocess.TimeoutExpired:
            pass


def destination(command):
    if not {'--exclusive', '--parallel', '--headless'}.issubset(command):
        raise ValueError('requires an exclusive headless parallel run')
    if command.count('--artifact-root') != 1 or command[-1] == '--artifact-root':
        raise ValueError('give one fresh --artifact-root DIR')
    root = Path(command[command.index('--artifact-root') + 1])
    if (root / 'host.csv').exists() or game(root):
        raise ValueError('reuse of a run directory')
    return root


def main(command):
    maps = command[:1] == ['--memory-map']
    if maps:
        from segments import Snapshots
        command = command[1:]
    root = destination(command)
    root.mkdir(exist_ok=True, parents=True)
    extra = (root / 'segments.csv').open('x') if maps else nullcontext()
    with extra as trace, (root / 'host.csv').open('x') as out, subprocess.Popen(command) as proc:
        try:
            observe(proc, root, out, Snapshots(trace) if maps else None)
        finally:
            code = proc.wait()  # A failed observer must not orphan the game's driver.
    return code


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
