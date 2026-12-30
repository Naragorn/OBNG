#!/usr/bin/env python3
"""Build a standalone Vulkan check and run only under the benchmark locks."""

import os
import subprocess
import sys

from bench_native import ICD, games, host, lock
from bench_plan import HERE
from merge_xr import ROOT


def main():
    if sys.argv[1:] != ['--exclusive'] or ROOT != ROOT.resolve():
        raise ValueError('requires --exclusive and the private build folder')
    with (host.SLOTS/'exclusive-gate.lock').open('rb') as gate, (host.SLOTS/'runs.lock').open('rb') as runs:
        lock(gate)
        lock(runs)
        games(None)
        inc = ROOT/'fork/src/ThirdParty/vulkan-headers/include'
        binary = ROOT/'present_probe'
        subprocess.run(['clang++', '-O2', '-std=c++17', '-Wall', '-Wextra', '-Wno-missing-field-initializers',
                        '-I', inc, HERE/'present_probe.cpp', '/usr/lib/libvulkan.so', '-o', binary], check=True)
        subprocess.run(['patchelf', '--set-interpreter', '/usr/lib/ld-linux-x86-64.so.2',
                        '--remove-rpath', binary], check=True)
        cache = ROOT/'probe-cache'
        cache.mkdir(exist_ok=True)
        env = dict(PATH='/usr/bin:/bin', HOME=str(cache), XDG_CACHE_HOME=str(cache),
                   VK_DRIVER_FILES=ICD, VK_LOADER_LAYERS_DISABLE='~implicit~',
                   XDG_RUNTIME_DIR=os.environ['XDG_RUNTIME_DIR'])
        games(None)
        subprocess.run([binary], check=True, env=env, cwd=cache, timeout=90)
        games(None)


if __name__ == '__main__':
    main()
