import unittest

from paired_pass_report import summaries, costs


def trace(change=''):
    lines = ['Log: summary at tick 0']
    for i,n in enumerate((99,1,3,101),1):
        lines += [f'Log: summary at tick {i*10_000_000}',
                  f'Probe: GPU passes - {n} frames read back (0 lost, 0 disjoint) '
                  f'first stamp to the last {i}; actor shadows 1; image space 2; '
                  '#0 1.0 (target 1280x800)',
                  'Probe: GPU passes - the largest pass lists, records a frame):' +
                  (' #0/405 4.0 (Grass, 6);' if i == 2 else '')]
    if change:
        lines[5] = lines[5].replace(*change)
    return lines


class PassWindows(unittest.TestCase):
    def test_strict_window_and_weight(self):
        total,parts,seconds = summaries(trace(),10**9,3*10**9,'1280x800')
        self.assertEqual((seconds,total.ready,len(parts)),(2,4,2))
        rows = list(costs(total,parts))
        self.assertEqual(rows[0],('elapsed','',2,2.75,3,''))
        self.assertEqual(rows[-1],('405','Grass',1,1,4,1.5))

    def test_shadow_then_scene(self):
        for size in ('1024x1024','1280x800','640x480','256x256'):
            rows=trace(('#0 1.0',f'#0 0.1 (target {size}); #1 1.0'))
            if size in ('1024x1024','256x256'):
                self.assertEqual(summaries(rows,10**9,3*10**9,'1280x800')[0].ready,4)
            else:
                with self.assertRaises(ValueError):
                    summaries(rows,10**9,3*10**9,'1280x800')

    def test_desktop_auxiliary_only(self):
        rows = [line.replace('1280x800','4036x3376') for line in
                trace(('#0 1.0','#0 0.1 (target 256x256); #1 1.0'))]
        with self.assertRaises(ValueError):
            summaries(rows,10**9,3*10**9,'4036x3376')

    def test_exclude(self):
        for change in (('0 lost','1 lost'),('0 disjoint','1 disjoint'),('1280','4036'),
                       ('1 frames','0 frames')):
            with self.assertRaises(ValueError):
                summaries(trace(change),10**9,3*10**9,'1280x800')
        with self.assertRaises(ValueError):
            summaries(trace(),10**9+100,3*10**9,'1280x800')
