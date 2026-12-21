import os
import unittest
from pathlib import Path


@unittest.skipUnless(os.getenv("ALTAR_EXE"), "requires private image")
class Fall(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from hit import Lab

        cls.lab = Lab(Path(os.environ["ALTAR_EXE"]))

    def test_timer_boundary_and_scaling(self):
        from fall import damage

        self.assertIsNone(damage(self.lab, 0.99))
        self.assertEqual(damage(self.lab, 1), 10)
        self.assertEqual(damage(self.lab, 2), 25)
        self.assertEqual(damage(self.lab, 2, rank=4), 12.5)
        self.assertEqual(damage(self.lab, 2, rank=3), 25)

    def test_does_not_dispatch_when_guarded(self):
        from fall import damage

        self.assertIsNone(damage(self.lab, 2, blocked=True))
        self.assertIsNone(damage(self.lab, 2, attached=True))
