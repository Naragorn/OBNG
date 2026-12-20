import unittest

import combat_allies as allies


class AllyTest(unittest.TestCase):
    def test_refuse_partial_and_unknown_observations(self):
        line = (
            'AllyCensus 100 200 steps=3 passes=3 checks=23 repeats=18 accepted=5 repeatAccepted=0 '
            'peakEnd=150 peak=17 collections=2 added=3 duplicate=14 longest=15 events=4 combat=4 '
            'members=18 actors=7 within=0 maxEvents=4 newCombat=0 newDetect=0 fanout=8 changed=3 '
            'fallback=0 other=0 lost=0 skipped=0'
        )
        pair = line.replace('100 200', '200 300').replace('150', '250')
        rows = allies.parse([line, pair])
        self.assertEqual(len(rows), 2)
        self.assertEqual(allies.total(rows)['checks'], 46)
        self.assertEqual(allies.peak(rows)['peak'], 17)
        for bad in [
            line,
            pair.replace('lost=0', 'lost=1'),
            pair.replace('other=0', 'other=2'),
            pair.replace('peak=17', 'peak=34'),
            pair[:-10],
        ]:
            with self.assertRaises(ValueError):
                allies.parse([line, bad])

    def test_select_whole_intervals_and_keep_the_peak_details(self):
        rows = [{'start': t, 'end': t + 10000000, 'peak': t} for t in range(43000000, 150000000, 10000000)]
        window = allies.complete_intervals(rows, 0)
        self.assertEqual(len(window), 9)
        self.assertEqual(allies.peak(window)['peak'], 133000000)
        with self.assertRaises(ValueError):
            allies.complete_intervals(rows[3:], 0)
