#!/usr/bin/env python3
"""Checks of tools/release/package.py's refusals."""
import configparser
import importlib.util
import os
import sys

spec = importlib.util.spec_from_file_location('package', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'package.py'))
p = importlib.util.module_from_spec(spec); spec.loader.exec_module(p)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


check(p.version_problem('0.1.0\n') is None, 'x.y.z')
check(p.version_problem('') is not None and p.version_problem('0.1') is not None and p.version_problem('v0.1.0') is not None, 'anything else')
GOOD = '[Shadow]\nSqrt=0\n[Route]\nStereoDraw=1\nStereoEyes=2\n[Probe]\nMemory=0\nLighting30Kinds=1\nHangWatch=1\n'
check(p.ini_problems(GOOD) == [], 'the player INI: the single pass on, nothing compared or measured')
for key in ('PeriodicAllies', 'CombatJoin', 'CombatActive', 'combatjoin', 'CombatLookup', 'combatlookup', 'CombatStop', 'combatstop'):
    for mode in ('0', '1', '2', '3', '4'):
        ini = GOOD.replace('[Route]', f'[Route]\n{key}={mode}')
        check(len(p.ini_problems(ini)) == int(mode not in ('0', '1')), f'{key} mode {mode}')
for key in ('SelectedPrefetch', 'SELECTEDPREFETCH', 'CellAnimPrefetch', 'CELLANIMPREFETCH', 'GrassSweep', 'grasssweep', 'GrassBound', 'GRASSBOUND', 'GrassTerrain', 'GrassEmpty'):
    for mode in ('0', '1', '2', '3', 'invalid'):
        ini = GOOD.replace('[Route]', f'[Route]\n{key}={mode}')
        check(len(p.ini_problems(ini)) == int(mode not in ('0', '2')), f'{key} mode {mode}')
check(len(p.ini_problems(GOOD.replace('Memory=0', 'CombatJoinTiming=1'))) == 1, 'join timing enabled')
check(len(p.ini_problems(GOOD.replace('Memory=0', 'CombatScripts=1'))) == 1, 'script trace enabled')
for preset in ('OBNG.ini', 'OBNG-player.ini'):
    ini = configparser.ConfigParser(strict=False, interpolation=None)
    ini.read(p.ROOT / 'plugin' / preset)
    check(ini.get('Route', 'CombatLookup', fallback='') == '1', f'{preset} uses the verified lookup')
    check(ini.get('Route', 'CombatStop', fallback='') == '1', f'{preset} uses the verified stop route')
check(p.ini_problems((p.ROOT / 'plugin/OBNG-player.ini').read_text()) == [], 'current player preset')
check(len(p.ini_problems(GOOD.replace('Sqrt=0', 'Sqrt=1'))) == 1, 'a shadow on')
check(len(p.ini_problems(GOOD.replace('Memory=0', 'Memory=1'))) == 1, 'a probe on')
check(len(p.ini_problems(GOOD.replace('StereoEyes=2', 'StereoEyes=1'))) == 1, 'the single pass at one eye')
check(len(p.ini_problems('[Route]\nStereoEyes=2\n')) == 1, 'StereoDraw missing')
check(len(p.ini_problems('')) == 2, 'an empty file: both stereo keys missing')
check(p.ini_problems('[Route]\nStereoDraw=1\nStereoEyes=2\n') == [], 'no [Shadow] and no [Probe] at all')
check(p.stale(10.0, {'a.cpp': 9.0, 'b.h': 11.0, 'c.h': 10.0}) == ['b.h'], 'only the sources newer than the DLL')
check(p.stale(10.0, {}) == [], 'no sources')
check(p.worker_problem(b'wrong converter') is not None, 'reject an unrelated or modified worker')
check(p.worker_problem(None) is None, 'a core build can omit the worker')
print('package-test:', 'FAILED' if failures else 'ok')
sys.exit(1 if failures else 0)
