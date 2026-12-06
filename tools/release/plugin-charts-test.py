#!/usr/bin/env python3
"""Checks of tools/release/plugin-charts.py (its decisions; the reading of runs is beats.py's, gpu-load.py's and
OBVR's frame-fixes-ab.py's)."""
import importlib.util, os
spec = importlib.util.spec_from_file_location('plugin_charts', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'plugin-charts.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


RUNS = '''wateraa-scout artifacts/shadow/wateraa-release-film/1/
framefixes-off-1 artifacts/shadow/frame-fixes-ab/a/
framefixes-release-1 artifacts/shadow/frame-fixes-ab/b/
framefixes-off-2 artifacts/shadow/frame-fixes-ab/c/
framefixes-release-2 artifacts/shadow/frame-fixes-ab/d/
wateraa-film-off artifacts/shadow/wateraa-release-film/2/
wateraa-cost-off-1 artifacts/shadow/wateraa-release-film/3/
wateraa-cost-on-1
foliage8-cost-on-2 artifacts/shadow/foliage-release-film/5/
foliage8-cost-on-1 artifacts/shadow/foliage-release-film/4/
foliage2-cost-off-1 artifacts/shadow/foliage-release-film/6/ (a note)
'''
g = m.group(RUNS)
check(g['framefixes'] == {'off': ['artifacts/shadow/frame-fixes-ab/a/', 'artifacts/shadow/frame-fixes-ab/c/'],
                          'on': ['artifacts/shadow/frame-fixes-ab/b/', 'artifacts/shadow/frame-fixes-ab/d/']},
      "Frame Fixes' rounds by side, release counted as on")
check(g['wateraa'] == {'off': ['artifacts/shadow/wateraa-release-film/3/']}, 'a cost run without its folder (the run did not end) left out')
check(g['foliage8'] == {'on': ['artifacts/shadow/foliage-release-film/4/', 'artifacts/shadow/foliage-release-film/5/']},
      'the rounds in their number, not the file order')
check(g['foliage2'] == {'off': ['artifacts/shadow/foliage-release-film/6/']}, 'a note after the folder ignored')
check('scout' not in str(g) and 'film-off' not in str(g), 'scouts and film runs are not cost rounds')

check(m.mean([2.0, 4.0]) == 3.0 and m.mean([]) is None and m.mean([None, 5.0]) == 5.0, 'the mean of the rounds; a round without the number left out')
check(m.change(2250.0, 1395.0) == '-38 %' and m.change(10.0, 10.04) == '+0 %' and m.change(0.0, 5.0) == '' and m.change(None, 1.0) == '',
      'the change with against without, in per cent; none from nothing')

rows = [('First frame after loading', 'ms', [2267.4, 2232.9], [1405.6, 1385.3])]
html = m.table(rows)
check('<td>2250</td><td>1395</td><td>-38 %</td>' in html, 'the table: the means, the change')
check('2267 / 2233' in html and '1406 / 1385' in html, "the table: each round's value")
check(m.table([]) == '', 'no rows: no table')
check(m.fmt(0.284) == '0.28' and m.fmt(11.23) == '11.2' and m.fmt(2250.15) == '2250' and m.fmt(None) == '-',
      'numbers to read: two digits under 1, one under 100, none above')

print('plugin-charts-test:', 'FAIL' if failures else 'ok', f'({failures} failures)' if failures else '')
raise SystemExit(1 if failures else 0)
