#!/usr/bin/env python3
"""Exclusive headless native Linux measurements. Never deploy into a game."""

import argparse
import csv
import fcntl
import json
import os
from pathlib import Path, PureWindowsPath
import platform
import re
import shutil
import signal
import subprocess
import sys
import time

import bench_plan as plan
from bench_assets import inventory
from combat_probe import REVISION

sys.path.insert(0, str(plan.PROJECT/'tools/bench/frames'))
import host

ROOT = plan.PROJECT/'build-engine/native30'
ICD = '/usr/share/vulkan/icd.d/radeon_icd.x86_64.json'
GAMESCOPE = '/usr/bin/gamescope'
BWRAP = '/usr/bin/bwrap'


def check_inputs(root):
    if inventory(root/'input') != json.loads((root/'assets.json').read_text()):
        raise ValueError('staged inputs changed')
    print('Verified', plan.digest(root/'assets.json'), flush=True)


def setup(root, run, vr, profile):
    src = root/'input'
    game = run/'bin'
    user = run/'user/My Games/Oblivion'
    local = run/'user/Local/Oblivion'
    for folder in (game, run/'home', run/'runtime', user/'Saves', local):
        folder.mkdir(parents=True, mode=0o700)
    save = plan.SAVE+'.ess'
    if (plan.digest(src/save) != plan.SAVE_SHA or plan.digest(src/'Oblivion_default.ini') != plan.INI_SHA
            or plan.digest(src/plan.PLUGINS.name) != plan.digest(plan.PLUGINS)):
        raise ValueError('invalid test fixture')
    shutil.copy2(root/'build/Oblivion', game)
    shutil.copy2(src/'Oblivion_default.ini', game)
    shutil.copy2(src/plan.PLUGINS.name, local/'Plugins.txt')
    shutil.copy2(src/save, user/'Saves')
    ini = plan.preset((game/'Oblivion_default.ini').read_bytes(), vr, profile)
    (run/'start.ini').write_bytes(ini)
    (user/'Oblivion.ini').write_bytes(ini)


def command(root, run, vr):
    w, h = map(str, plan.DESKTOP)
    args = [GAMESCOPE, '--backend', 'headless', '-W', w, '-H', h, '-w', w, '-h', h, '-r', '1000', '--',
            BWRAP, '--ro-bind', '/', '/', '--dev-bind', '/dev', '/dev', '--proc', '/proc',
            '--tmpfs', '/home', '--tmpfs', '/tmp', '--ro-bind', '/tmp/.X11-unix', '/tmp/.X11-unix',
            '--bind', str(run), '/home/bench', '--ro-bind', str(root/'input/Data'), '/home/bench/bin/Data',
            '--ro-bind', str(root/'build/VkShaders'), '/home/bench/bin/VkShaders',
            '--ro-bind', str(root/'build/Glyphs'), '/home/bench/bin/Glyphs',
            '--unshare-net', '--die-with-parent', '--chdir', '/home/bench/bin']
    env = dict(HOME='/home/bench/home', VIBLIVION_USER_DIR='/home/bench/user', TMPDIR='/tmp',
               XDG_CACHE_HOME='/home/bench/home/.cache', XDG_DATA_HOME='/home/bench/home/.local/share',
               XDG_RUNTIME_DIR='/home/bench/runtime', SDL_VIDEODRIVER='x11')
    if vr:
        args += ['--ro-bind', str(root/'xr'), '/home/xr']
        env.update(XR_RUNTIME_JSON='/home/xr/standin-xr.json', STANDIN_XR_OUT='/home/bench/bin',
                   STANDIN_XR_WIDTH=str(plan.EYE[0]), STANDIN_XR_HEIGHT=str(plan.EYE[1]),
                   STANDIN_XR_HZ=str(plan.RATE), STANDIN_XR_MOTION='0', STANDIN_XR_RGBA_ONLY='0',
                   STANDIN_XR_SHOT_EVERY='0')
    for key, value in env.items():
        args.extend(('--setenv', key, value))
    return args + ['./Oblivion']


def games(directory, processes=Path('/proc')):
    own = []
    for proc in processes.glob('[0-9]*'):
        try:
            name = (proc/'cmdline').read_bytes().split(b'\0', 1)[0].decode(errors='replace')
            if PureWindowsPath(name).name.lower() not in ('oblivion.exe', 'oblivion', 'oblivion64'):
                continue
            try:
                ours = directory is not None and directory.samefile(proc/'cwd')
            except PermissionError:
                ours = False
            if not ours or own:
                raise RuntimeError(f'other game running: {proc.name}')
            own.append(proc)
        except (FileNotFoundError, ProcessLookupError, PermissionError):
            continue
    return next(iter(own), None)


def lock(file):
    stop = time.monotonic() + 1800
    while True:
        try:
            fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            return
        except BlockingIOError:
            if time.monotonic() > stop:
                raise TimeoutError('another harness run holds the lock')
            time.sleep(2)


def check_device(log, offset):
    if not log.is_file():
        return offset
    with log.open('rb') as f:
        f.seek(offset)
        if b'VK_ERROR' in f.read():
            raise RuntimeError(f'Vulkan failure, stopped series: {log}')
        # A partial line can straddle two host polls.
        return max(0, f.tell()-16)


def monitor(child, run):
    sensors = host.sensors()
    offset = 0
    deadline = time.monotonic() + 240
    with (run/'host.csv').open('x') as out:
        writer = csv.writer(out)
        writer.writerow(host.HEADER)
        while child.poll() is None:
            if time.monotonic() > deadline:
                raise TimeoutError('native harness timed out')
            offset = check_device(run/'bin/RHI.log', offset)
            proc = games(run/'bin')
            if proc:
                try:
                    row = host.sample(proc, monitor=sensors)
                except (FileNotFoundError, ProcessLookupError):
                    row = None
                if row:
                    writer.writerow(row)
                    out.flush()
            try:
                child.wait(timeout=1)
            except subprocess.TimeoutExpired:
                continue
    check_device(run/'bin/RHI.log', offset)
    return child.wait()


def launch(run, args):
    env = dict(PATH='/usr/bin:/bin', LANG='C.UTF-8', HOME=str(run/'home'), TMPDIR=str(run/'runtime'),
               XDG_RUNTIME_DIR=os.environ['XDG_RUNTIME_DIR'], VK_DRIVER_FILES=ICD,
               VK_LOADER_LAYERS_DISABLE='~implicit~')
    with (run/'stdout.log').open('xb') as log:
        proc = subprocess.Popen(args, cwd=run, env=env, stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=True)
        try:
            return monitor(proc, run)
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()


def manifest(root, run, vr, profile):
    cpu = Path('/proc/cpuinfo').read_text()
    files = [Path(p) for p in (GAMESCOPE, BWRAP, ICD, '/usr/lib/libvulkan_radeon.so',
                               '/usr/lib/libopenxr_loader.so.1')]
    return dict(scenario='market-road', fork=REVISION, obng=subprocess.check_output(['git', 'rev-parse', 'HEAD'],
                cwd=plan.PROJECT, text=True).strip(), vr=vr, profile=profile,
                kernel=platform.release(), cpu=re.search(r'model name\s+: (.*)', cpu)[1],
                files={str(f): plan.digest(f) for f in files}, runtime=inventory(root/'xr'),
                binary=plan.digest(run/'bin/Oblivion'), ini=plan.digest(run/'start.ini'),
                assets=plan.digest(root/'assets.json'), shaders=inventory(root/'build/VkShaders'),
                glyphs=inventory(root/'build/Glyphs'), plan=plan.digest(plan.HERE/'bench_plan.py'),
                runner=plan.digest(Path(__file__)), command=command(root, Path('RUN'), vr))


def measure(root, name, vr, profile, configure=None):
    if not re.fullmatch('[a-zA-Z0-9][a-zA-Z0-9_-]*', name):
        raise ValueError('invalid name')
    run = root/'runs'/name
    if run.resolve() != run:
        raise ValueError('no symlinked run directories')
    run.mkdir(parents=True)
    setup(root, run, vr, profile)
    meta = manifest(root, run, vr, profile)
    if configure:
        configure(root, run, meta)
    path = run/'meta.json'
    path.write_text(json.dumps(meta, indent=2)+'\n')
    games(None)
    print('Starting', run, flush=True)
    meta['started'] = time.monotonic_ns()
    args = [str(run) if value == 'RUN' else value for value in meta['command']]
    meta['exit'] = launch(run, args)
    meta['finished'] = time.monotonic_ns()
    games(None)
    path.write_text(json.dumps(meta, indent=2)+'\n')
    harness = run/'bin/Harness.log'
    if (meta['exit'] or not (run/'bin/game.bin').is_file() or not harness.is_file()
            or ' quit\n' not in harness.read_text(errors='replace')):
        raise RuntimeError(f"missing game trace, quit or clean exit, inspect {run}/stdout.log")
    print('Finished', run.name, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exclusive', action='store_true', required=True)
    parser.add_argument('--check-inputs', action='store_true')
    parser.add_argument('runs', nargs='+', metavar='NAME:desktop|xr[:profile]')
    args = parser.parse_args()
    if ROOT.resolve() != ROOT:
        parser.error('use the private build-engine/native30 folder')
    with (host.SLOTS/'exclusive-gate.lock').open('rb') as gate, (host.SLOTS/'runs.lock').open('rb') as runs:
        lock(gate)
        lock(runs)
        games(None)
        if args.check_inputs:
            check_inputs(ROOT)
        for spec in args.runs:
            m = re.fullmatch(r'([^:]+):(desktop|xr)(:profile)?', spec)
            if not m:
                parser.error(spec)
            measure(ROOT, m[1], m[2] == 'xr', bool(m[3]))
        if args.check_inputs:
            check_inputs(ROOT)


if __name__ == '__main__':
    main()
