#!/usr/bin/env python3
"""Checks of tools/release/gpu-load.py."""
import importlib.util, os
spec = importlib.util.spec_from_file_location('gpu_load', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'gpu-load.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


check(m.stamp(100.25, '37, 1275, 97.13') == '100.250 37 1275 97.13', "nvidia-smi's line stamped with the clock")
check(m.stamp(100.0, '[N/A], 1275, 97.13') is None, 'a sample the driver could not read: left out')
check(m.stamp(100.0, 'Failed to initialize NVML') is None, 'an error line: left out')

TEXT = '10.000 40 2000 200.5\n10.500 60 2000 210.5\nbroken\n11.000 80 1800 220.0\n12.000 99 1700 300.0\n'
s = m.parse(TEXT)
check(s == [(10.0, 40, 2000, 200.5), (10.5, 60, 2000, 210.5), (11.0, 80, 1800, 220.0), (12.0, 99, 1700, 300.0)],
      'the samples in order; a broken line left out')
check(m.parse('') == [], 'an empty file: no samples')

w = m.window(s, 10.2e7, 11.5e7)
check(w == {'samples': 2, 'load_mean': 70.0, 'load_max': 80, 'mhz_mean': 1900.0, 'watt_mean': 215.25},
      'the samples between two capture ticks (100 ns): their mean and the highest load')
check(m.window(s, 10.0e7, 10.0e7)['samples'] == 1, 'a sample on the edge counts')
check(m.window(s, 20e7, 30e7) == {'samples': 0}, 'no sample inside: says so, no mean of nothing')
check(m.window([], 0, 1e9) == {'samples': 0}, 'no samples at all: the same')

print('gpu-load-test:', 'FAIL' if failures else 'ok', f'({failures} failures)' if failures else '')
raise SystemExit(1 if failures else 0)
