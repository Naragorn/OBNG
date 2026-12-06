#!/usr/bin/env python3
"""Checks of tools/release/flicker.py."""
import importlib.util, os
import numpy as np
spec = importlib.util.spec_from_file_location('flicker', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'flicker.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


check(m.parse_band('far=250-450') == ('far', 250, 450), 'a band: name, first row, row after the last')
check(m.parse_band('broken') is None and m.parse_band('x=5-5') is None and m.parse_band('x=9-3') is None,
      'a band without rows or upside down: refused')

still = np.zeros((4, 10, 6), np.float32)
check(m.change(still, [('all', 0, 10)]) == {'all': 0.0}, 'a still picture changes by nothing')

f = np.zeros((3, 10, 6), np.float32)
f[1, 0:5] = 6.0  # the top half flips up and back: 6 grey a pixel in each of the two steps
r = m.change(f, [('top', 0, 5), ('bottom', 5, 10), ('all', 0, 10)])
check(r == {'top': 6.0, 'bottom': 0.0, 'all': 3.0}, 'the mean change from one frame to the next, a band each')
check(m.change(f[:1], [('all', 0, 10)]) == {}, 'one frame: no change to measure')

print('flicker-test:', 'FAIL' if failures else 'ok', f'({failures} failures)' if failures else '')
raise SystemExit(1 if failures else 0)
