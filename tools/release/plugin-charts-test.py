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
wateraa-flatcost-off-1 artifacts/shadow/wateraa-release-film-flat/7/
wateraa-flatcost-on-1 artifacts/shadow/wateraa-release-film-flat/8/
wateraa-cost-off-2-nosteam artifacts/shadow/wateraa-release-film/9/ (hung)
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
check(g['wateraa-flat'] == {'off': ['artifacts/shadow/wateraa-release-film-flat/7/'], 'on': ['artifacts/shadow/wateraa-release-film-flat/8/']},
      "the flat game's cost rounds under their own key")
check('/9/' not in str(g), 'a run marked after its round (-nosteam) is not a round')
g8d = m.group('foliage8d-cost-off-1 artifacts/shadow/foliage-release-film/10/\n'
              'foliage8d-flatcost-on-1 artifacts/shadow/foliage-release-film-flat/11/\n')
check(g8d == {'foliage8d': {'off': ['artifacts/shadow/foliage-release-film/10/']},
              'foliage8d-flat': {'on': ['artifacts/shadow/foliage-release-film-flat/11/']}},
      "FoliageAA at 8x with the default passes (2 / 2) under keys of their own, VR and flat")
check(m.PLUGINS['foliage8d'][:2] == ('FoliageAA', 'cost-8x-default') and m.PLUGINS['foliage8d-flat'][:2] == ('FoliageAA', 'cost-8x-default-flat')
      and '2 / 2' in m.PLUGINS['foliage8d'][3] and '2 / 2' in m.PLUGINS['foliage8d-flat'][3],
      'the 8x runs with the default passes have their charts, named for the passes')

vr = m.cost_table({'off': [{'fps': 85.0, 'work_median': 9.2, 'work_p99': 12.0, 'late_percent': 5.0, 'gpu_load_mean': 60.0}],
                   'on': [{'fps': 26.0, 'work_median': 33.0, 'work_p99': 41.0, 'late_percent': 100.0, 'gpu_load_mean': 99.0}]}, flat=False)
check([r[0] for r in vr] == ['GPU busy', 'Frames a second', "A frame's work, median", "A frame's work, 99th percentile", 'Late beats'],
      'VR: the GPU, the frame rate, the work, the beats missed')
check(vr[1][2:] == ([85.0], [26.0]), 'VR: each round under its side')
flat = m.cost_table({'off': [{'fps': 140.0, 'work_median': 7.1, 'work_p99': 9.0, 'low1_fps': 95.0, 'gpu_load_mean': 70.0}],
                     'on': [{'fps': 120.0, 'work_median': 8.3, 'work_p99': 11.0, 'low1_fps': 80.0}]}, flat=True)
check([r[0] for r in flat] == ['GPU busy', 'Frames a second', 'Frame time, median', 'Frame time, 99th percentile', 'Slowest 1 % of frames'],
      'flat: the frame time and the 1 % low, no headset beats')
check(flat[0][2:] == ([70.0], [None]), 'a round without a GPU log: None, left out of the mean')
log = 'HandScript: mark film (t=41.02 s, line 61, scene call 1689, tick 214519710825)\nOther\nHandScript: mark end (t=62.01 s, line 68, scene call 2228, tick 214729592883)'
check(m.mark_ticks(log) == {'film': 214519710825, 'end': 214729592883} and m.mark_ticks('') == {},
      "the marks' ticks from OBVR.log (a flat run has no capture to take them from)")
check(m.PLUGINS['wateraa-flat'][0] == 'WaterAA' and m.PLUGINS['foliage8-flat'][0] == 'FoliageAA' and m.PLUGINS['foliage2-flat'][:2] == ('FoliageAA', 'cost-2x-flat'),
      'the flat keys have their pages')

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
