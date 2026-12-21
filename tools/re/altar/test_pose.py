import io
import math
import os
import struct
import unittest

from pose import delta, records


def block(*, count=2, x=1.0, turn=0, host=22, tick=100):
    header = struct.pack("<QQQII3d", tick, host, 33, 0x320, count, 10, 11, 12)
    root = struct.pack("<12d", 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0)
    joint = struct.pack(
        "<12d", 0, 0, math.sin(turn), math.cos(turn), x, 2, 3, 0, 1, 1, 1, 0
    )
    return header + root + joint


class Pose(unittest.TestCase):
    def test_compare_without_assuming_quaternion_sign(self):
        a, b, c = records(
            io.BytesIO(
                block()
                + block(x=4, turn=math.pi, tick=102)
                + block(turn=math.pi / 4, tick=105)
            )
        )
        self.assertAlmostEqual(delta(a, b).distance, 3)
        self.assertAlmostEqual(delta(a, b).angle, 0)
        self.assertAlmostEqual(delta(a, c).angle, 90)
        self.assertEqual(delta(a, c).joint, 1)

    def test_reject_bad_frames(self):
        for raw in (
            block()[:-1],
            block(count=1025),
            block(x=math.inf),
            block()[:37],
            block(host=0),
        ):
            with self.assertRaises(ValueError):
                list(records(io.BytesIO(raw)))

    def test_no_cross_binding_or_backwards_sample(self):
        a, b, c = records(
            io.BytesIO(block() + block(host=44, tick=102) + block(tick=99))
        )
        with self.assertRaises(ValueError):
            delta(a, b)
        with self.assertRaises(ValueError):
            delta(a, c)


@unittest.skipUnless(os.getenv("ALTAR_EXE"), "requires private image")
class Gates(unittest.TestCase):
    def test_pawn_gates(self):
        from pathlib import Path

        from hit import Lab
        from pose_gates import branches

        lab = Lab(Path(os.environ["ALTAR_EXE"]))
        self.assertEqual(branches(lab, 0), (False, False))
        self.assertEqual(branches(lab, 1), (True, True))
        self.assertEqual(branches(lab, 0, observe_reaction=True), (True, False))

    def test_isolate_each_destination(self):
        from pathlib import Path

        from hit import Lab
        from pose_gates import split

        lab = Lab(Path(os.environ["ALTAR_EXE"]))
        self.assertEqual(split(lab, "pawn"), ["pawn"])
        self.assertEqual(split(lab, "delegates"), ["listener", "listener"])
        with self.assertRaises(ValueError):
            split(lab, "both")
