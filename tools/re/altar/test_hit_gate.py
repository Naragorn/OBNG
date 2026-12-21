"""One test pair and at most one outstanding hit. No game memory."""

import unittest
from dataclasses import replace

from hit_gate import Hit, Trial


class TestTrial(unittest.TestCase):
    def setUp(self):
        self.trial = Trial(91)
        self.hit = Hit(91, 3, 0x14, 0x1FC43, 7)
        self.trial.bind(3)

    def test_only_the_armed_player_target_pair_is_intercepted(self):
        trial, hit = self.trial, self.hit
        self.assertFalse(trial.intercept(hit))
        self.assertTrue(trial.arm(hit))
        for wrong in (
            replace(hit, source=0x1CB97),
            replace(hit, target=0x1CB97),
            replace(hit, generation=4),
            replace(hit, run=92),
            replace(hit, swing=8),
        ):
            self.assertFalse(trial.intercept(wrong))
            self.assertFalse(trial.resolve(wrong))
            self.assertFalse(trial.arm(wrong))
        self.assertFalse(trial.resolve(hit))
        self.assertTrue(trial.intercept(hit))
        self.assertTrue(trial.intercept(hit))
        self.assertTrue(trial.resolve(hit))
        self.assertTrue(trial.intercept(hit))
        self.assertFalse(trial.resolve(hit))
        self.assertFalse(trial.arm(hit))
        self.assertTrue(trial.arm(replace(hit, swing=8)))
        self.assertFalse(trial.resolve(hit))

    def test_retire_before_reuse(self):
        trial, hit = self.trial, self.hit
        self.assertTrue(trial.arm(hit))
        self.assertTrue(trial.intercept(hit))
        trial.bind(3)
        self.assertFalse(trial.arm(replace(hit, swing=8)))
        trial.bind(0)
        self.assertFalse(trial.resolve(hit))
        self.assertFalse(trial.intercept(hit))
        trial.bind(3)
        self.assertFalse(trial.arm(replace(hit, swing=8)))
        trial.bind(4)
        self.assertFalse(trial.resolve(hit))
        new = replace(hit, generation=4, swing=8)
        self.assertTrue(trial.arm(new))
        self.assertTrue(trial.intercept(new))
        self.assertFalse(trial.resolve(hit))
        self.assertTrue(trial.resolve(new))

    def test_replacement_without_gap_invalidates_pending(self):
        trial, hit = self.trial, self.hit
        self.assertTrue(trial.arm(hit))
        self.assertTrue(trial.intercept(hit))
        trial.bind(4)
        self.assertFalse(trial.resolve(hit))
        self.assertFalse(trial.arm(replace(hit, generation=4)))
        self.assertFalse(trial.arm(replace(hit, generation=4, swing=8, source=2)))
        self.assertFalse(trial.arm(replace(hit, generation=4, swing=8, target=2)))
        self.assertFalse(trial.arm(replace(hit, generation=4, swing=8, run=92)))

    def test_no_session_or_no_link(self):
        with self.assertRaises(ValueError):
            Trial(0)
        trial = Trial(91)
        self.assertFalse(trial.arm(replace(self.hit, generation=0)))
        self.assertFalse(trial.arm(self.hit))
        trial.bind(3)
        self.assertFalse(trial.arm(replace(self.hit, swing=0)))
