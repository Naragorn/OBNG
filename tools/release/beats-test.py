#!/usr/bin/env python3
"""Checks of tools/release/beats.py: the beats from waits and presents, what is left out, the summary, the series."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('beats', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'beats.py'))
b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


MS = 10000  # ticks a millisecond
# Four waits ending at 0, 11, 22, 44 ms (the last beat two periods long); each wait starts 2 ms before its end.
waits = [(-2 * MS, 0), (9 * MS, 11 * MS), (20 * MS, 22 * MS), (42 * MS, 44 * MS)]
presents = [(5 * MS, 6 * MS), (16 * MS, 17 * MS), (30 * MS, 31 * MS)]
got = b.beats(waits, presents)
check(len(got) == 3, 'three beats between four waits')
check(got[0] == {'tick': 0, 'beat': 11.0, 'render': 6.0, 'update': 3.0}, 'the render to the present end, the update to the next wait')
check(got[2]['beat'] == 22.0 and got[2]['render'] == 9.0 and got[2]['update'] == 11.0, 'the long beat')
check(len(b.beats(waits, presents[1:])) == 2, 'a beat without a present of its own is left out')
check(len(b.beats(waits, presents, menu_starts=[16 * MS + 5])) == 2, 'a frame behind a menu is left out')
check(b.beats(waits, presents, marks=[-10000000]) == [], 'the beats 1 s after a mark are the picture\'s')
check(len(b.beats(waits, presents, marks=[-7950 * MS // 10])) == 1, 'from 0.8 s after the mark on, not before')
check(len(b.beats(waits, presents, marks=[-10000000], skip_pictures=False)) == 3, 'unless asked')
check(len(b.beats(waits, presents, marks=[11 * MS - 30000000])) == 3, '3 s after a mark counts again')
check(b.beats([], []) == [] and b.beats(waits[:1], presents) == [], 'no waits, one wait: no beat')

s = b.summary(got, 90.0)
check(s['frames'] == 3 and s['seconds'] == 0.04 and s['fps'] == 68.2, 'frames over the time they took')
check(s['work_median'] == 9.0 and s['longest'] == 22.0 and s['late_percent'] == 33.33, 'the work, the longest beat, the late share')
check(s['render_median'] == 6.0 and s['update_median'] == 3.0 and s['work_p99'] == 20.0, 'the parts and the 99th percentile')
check(b.summary([], 90.0) is None, 'no beats: no summary')
check(b.between(got, 1, 11 * MS) == got[1:2], 'the stretch between two ticks')
check(b.percentile([1, 2, 3, 4], 0.5) == 3 and b.percentile([5], 0.99) == 5, 'the percentile')

SEC = 10000000
steady = [{'tick': int(k * SEC / 90), 'beat': 1000 / 90, 'render': 5.0, 'update': 2.0} for k in range(90)]
long = steady + [{'tick': SEC, 'beat': 1200.0, 'render': 1190.0, 'update': 5.0}, {'tick': int(2.2 * SEC), 'beat': 11.1, 'render': 5.0, 'update': 2.0}]
rows = b.series(long, 0, 0.5)
check([r[0] for r in rows] == [0.0, 0.5, 1.0, 1.5, 2.0], 'a row a window, the empty one too')
check(rows[0][1] == 90.0 and rows[0][2] == 7.0, 'frames a second and the work in a steady window')
check(rows[2][1] == 0.8 and rows[3] == [1.5] + rows[2][1:], 'the window a long frame covers carries that frame')
check(b.series([], 0) == [], 'no beats: no rows')
print('beats-test:', 'FAILED' if failures else 'ok')
sys.exit(1 if failures else 0)
