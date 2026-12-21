import os
import unittest
from pathlib import Path

import replay


def output(action, name, result):
    return [f"11.123 con: {name} >> {result}", f'11.123 console: "0001FC43".{action}']


def xyz(i):
    return [
        line
        for axis in "xyz"
        for line in output(f"getpos {axis}", f"GetPos: {axis.upper()}", i)
    ]


def trace():
    return (
        ["1.000 console: coc WeynonPrioryHouse"]
        + xyz(10)
        + output("getav health", "GetActorValue: Health", 16)
        + xyz(20)
        + ['16.100 console: "0001FC43".modav health -5']
        + output("getav health", "GetActorValue: Health", 11)
        + output("getdisabled", "GetDisabled", 1)
        + output("getdisabled", "GetDisabled", 0)
        + xyz(30)
        + output("getav health", "GetActorValue: Health", 16)
        + output("getdisabled", "GetDisabled", 1)
        + ["28.000 quit"]
    )


class TestTrace(unittest.TestCase):
    def test_phases(self):
        plan = replay.plan(trace())
        self.assertIn('"0001FC43".setpos x 10.00', plan["first"])
        self.assertIn('"0001FC43".setpos y 20.00', plan["second"])
        self.assertIn('"0001FC43".setpos z 30.00', plan["return"])
        self.assertEqual(plan["health"], ['"0001FC43".modav health -5'])
        self.assertEqual(plan["hide"], ['"0001FC43".disable'])

    def test_fail_closed(self):
        data = trace()
        for bad in (
            data[:-1],
            data + data,
            data[:2] + data[3:],
            data[:9] + ["syntax error"] + data[9:],
        ):
            with self.assertRaises(ValueError):
                replay.plan(bad)
        for old, new in (
            (">> 10", ">> nan"),
            ("0001FC43", "0001FC44"),
            (">> 11", ">> 12"),
            ("GetDisabled >> 0", "GetDisabled >> 1"),
            ("GetPos: X", "GetPos: Z"),
            ("PrioryHouse", "Market"),
        ):
            with self.assertRaises(ValueError):
                replay.plan([line.replace(old, new) for line in data])

    def test_probe_rejects_mismatches(self):
        line = "1 6 0001fc43 00025200 100 100 10 10 10 1 1 1 0 0 50 50 50"
        self.assertTrue(replay.matches(line, (10, 10, 10), 0x100))
        self.assertFalse(replay.matches(line, (10, 10, 10), 0x200))
        for old, new in (
            (" 6 ", " 5 "),
            (" 100 ", " 200 "),
            ("10 10 10", "10 11 10"),
            (" 1 1 1 ", " 1 0 1 "),
            ("0001fc43", "00010000"),
            ("10 10 10", "nan 10 10"),
            (" 100 ", " ? "),
            ("10 10 10", "10 ? 10"),
            ("0 50", "800 50"),
            ("0 50", "x 50"),
            ("1 0 0 50", "1 1 0 50"),
        ):
            self.assertFalse(
                replay.matches(line.replace(old, new), (10, 10, 10), 0x100)
            )


@unittest.skipUnless(os.getenv("ALTAR_EVIDENCE"), "requires the local December capture")
class TestDecemberCapture(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = Path(os.environ["ALTAR_EVIDENCE"])
        cls.lines = (root / "Harness.log").read_text().splitlines()
        samples = (root / "AltarWatch.txt").read_text().splitlines()
        cls.rows = {int(row.split()[0]): row for row in samples}
        cls.sample_count = len(samples)

    def test_motion(self):
        self.assertEqual(self.sample_count, 2470)
        self.assertEqual(len(self.rows), self.sample_count)
        targets = replay.capture(self.lines)
        for target, before, after in zip(
            targets,
            (31559332, 31587833, 31671086),
            (31561085, 31608082, 31680081),
            strict=True,
        ):
            self.assertTrue(replay.matches(self.rows[before], target, 0x260DF))
            self.assertFalse(replay.matches(self.rows[after], target, 0x260DF))

    def test_controls(self):
        for tick, xyz in (
            (31561085, (428.860, 616.720, -147.832)),
            (31608082, (347.180, 476.090, -147.744)),
            (31680081, (426.947, 636.920, -147.832)),
            (31923828, (322.160, 784.330, -147.832)),
            (31926577, (426.947, 636.920, -147.832)),
            (31939083, (347.180, 476.090, -180.770)),
            (31940582, (347.180, 476.090, -147.744)),
            (32033076, (356.974, 422.424, -147.744)),
            (32070333, (356.974, 422.424, -147.832)),
        ):
            self.assertTrue(replay.matches(self.rows[tick], xyz, 0x260DF), tick)

    def test_links(self):
        for tick, state in (
            (31541827, 6),
            (31629333, 2),
            (31644333, 6),
            (32054141, 3),
            (32066899, 6),
            (32100330, 2),
        ):
            fields = self.rows[tick].split()
            self.assertEqual(fields[1:4], [str(state), "0001fc43", "00025200"])
            self.assertEqual(fields[9:12], ["1" if state == 6 else "0"] * 3)
        self.assertTrue(all(row.split()[12] == "0" for row in self.rows.values()))


if __name__ == "__main__":
    unittest.main()
