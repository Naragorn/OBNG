#!/usr/bin/env python3
"""Checks of tools/release/charts.py's mean over the rounds."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('charts', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'charts.py'))
c = importlib.util.module_from_spec(spec); spec.loader.exec_module(c)
checks = [(c.mean_of([{'fps': 44.0, 'late': 1.0}, {'fps': 46.0, 'late': 2.0}]) == {'fps': 45.0, 'late': 1.5}, 'the mean of each number'),
          (c.mean_of([{'fps': 44.0}, None]) == {'fps': 44.0}, 'a round without the stretch is left out'),
          (c.mean_of([None]) is None and c.mean_of([]) is None, 'no round: none')]
failed = [what for ok, what in checks if not ok]
print('charts-test:', 'FAILED ' + '; '.join(failed) if failed else 'ok')
sys.exit(1 if failed else 0)
