"""Recheck the private 2026-12-21 melee windows. No addresses cross sessions."""

import os
import unittest
from pathlib import Path

from hit_gate import Hit, Trial


def samples(folder):
    log = folder / "AltarLive.log"
    rows = iter(log.read_text().splitlines())
    result = {}
    for line in rows:
        hit = line.split()
        sample = next(rows).split()
        if (
            len(hit) != 21
            or hit[0] != "hit"
            or len(sample) != 20
            or hit[1] != sample[0]
            or int(hit[1]) in result
        ):
            raise ValueError("invalid or unpaired sample")
        result[int(hit[1])] = hit, sample
    return result


@unittest.skipUnless(os.getenv("ALTAR_HIT"), "requires private melee captures")
class HitCapture(unittest.TestCase):
    def folder(self, trial):
        return Path(os.environ["ALTAR_HIT"]) / f"trial{trial}"

    def window(self, trial, label, frozen):
        folder = self.folder(trial)
        rows = samples(folder)
        start, end = [
            int((folder / f"{label}.{side}").read_text().split()[1])
            for side in ("before", "after")
        ]
        self.assertIn(start, rows)
        self.assertIn(end, rows)
        self.assertLess(start, end)
        window = [row for tick, row in rows.items() if start <= tick <= end]
        first, mode = window[0]
        self.assertGreater(int(first[2]), 0)
        self.assertGreater(int(first[5]), 0)
        for hit, state in window:
            self.assertEqual(hit[2], first[2])
            self.assertEqual(hit[5:8], [first[5], "122.000000", "0.000000"])
            self.assertEqual(hit[13:], first[13:])
            self.assertEqual(state[5:8], ["6", "000260df", "000260df"])
            self.assertEqual(state[1:4], ["2", "4", "0"] if frozen else ["1", "0", "0"])
            if frozen:
                self.assertEqual(state[4], mode[4])
                self.assertEqual(state[11], "1")
        if not frozen:
            self.assertGreater(float(window[-1][1][4]), float(mode[4]))
        events = []
        for line in (folder / "events.txt").read_text().splitlines():
            row = line.split()
            if row[1].isdigit() and start <= int(row[1]) <= end:
                events.append(row)
        self.assertEqual(events[0][4], "detect")
        self.assertEqual(events[0][6], "0x46ba9b7")
        return window, events

    def test_retail_damage_and_return(self):
        for trial, label in ((2, "A5"), (3, "B2"), (4, "C")):
            with self.subTest(trial=trial):
                window, events = self.window(trial, label, trial != 2)
                first, last = window[0][0], window[-1][0]
                self.assertEqual(first[3:5], ["16.000000", "0.000000"])
                self.assertEqual(last[3:5], ["15.000001", "-3.870528"])
                self.assertNotEqual(window[0][1][8:10], window[-1][1][8:10])
                for name in (
                    "contact",
                    "reverse",
                    "damage",
                    "delta",
                    "store",
                    "forward",
                    "reaction",
                    "pushback",
                    "force",
                ):
                    self.assertEqual(sum(row[4] == name for row in events), 1, name)
                trace = {row[4]: row for row in events}
                self.assertEqual(
                    trace["contact"][5:9],
                    trace["forward"][5:7] + trace["forward"][8:10],
                )
                self.assertEqual(trace["contact"][5:7], ["0x14", "0x1fc43"])
                self.assertEqual(int(trace["contact"][8], 16), int(first[14], 16))
                self.assertEqual(int(trace["reverse"][8], 16), int(first[13], 16))
                self.assertEqual(trace["store"][3], "0x6883e6b")
                self.assertEqual(trace["delta"][5], "8")
                self.assertEqual(trace["delta"][6], trace["store"][6])
                self.assertAlmostEqual(float(trace["store"][6]), float(last[4]))
                self.assertEqual(trace["damage"][6], trace["forward"][7])
                self.assertEqual(trace["reaction"][5], trace["reaction"][6])
                self.assertEqual(int(trace["reaction"][5], 16), int(first[15], 16))
                self.assertEqual(trace["force"][5:7], ["0x1fc43", "8"])
                self.assertAlmostEqual(float(trace["force"][8]), 12.129472, places=5)
                self.assertNotEqual(trace["reverse"][2], trace["contact"][2])
                if trial >= 3:
                    self.assertEqual(trace["weapon"][6], "0x9dac5")
                    self.assertEqual(trace["subtotal"][5], trace["damage"][6])
                    self.assertEqual(trace["pushback"][5], trace["pushback"][6])

    def test_a_miss_is_not_an_interception(self):
        window, events = self.window(2, "A4", False)
        self.assertEqual([row[4] for row in events], ["detect"] * 9)
        self.assertTrue(all(hit[3:5] == ["16.000000", "0.000000"] for hit, _ in window))

    def test_pending_decision_across_actual_binding_gap(self):
        rows = samples(self.folder(2))
        old, gap, new = (rows[t][0] for t in (8873214, 8915614, 8936015))
        self.assertEqual(old[13:15], new[13:15])
        self.assertNotEqual(old[15], new[15])
        self.assertEqual([old[2], gap[2], new[2]], ["3", "0", "4"])
        gate = Trial(1)
        gate.bind(int(old[2]))
        event = Hit(1, int(old[2]), 0x14, 0x1FC43, 1)
        self.assertTrue(gate.arm(event))
        self.assertTrue(gate.intercept(event))
        gate.bind(int(gap[2]))
        self.assertFalse(gate.resolve(event))
        gate.bind(int(new[2]))
        self.assertFalse(gate.resolve(event))

    def test_selective_interception_and_restored_delivery(self):
        blocked, events = self.window(4, "D", True)
        normal, live = self.window(4, "C", True)
        first, start = blocked[0]
        self.assertEqual(len(blocked), 24)
        self.assertEqual(first[13:], normal[0][0][13:])
        self.assertEqual(start[8:11], normal[0][1][8:11])
        for hit, state in blocked:
            self.assertEqual(hit[3:5], ["16.000000", "0.000000"])
            self.assertEqual(state[8:11], start[8:11])
        self.assertEqual(
            [e[4] for e in events if e[4] != "detect"],
            ["contact", "consumer", "skip"],
        )
        self.assertEqual(events[3][5:], ["1", "1", "0x48527dd", "True", "False"])
        self.assertEqual(events[1][5:9], events[2][5:9])
        self.assertEqual(events[2][5:], next(e[5:] for e in live if e[4] == "consumer"))
        self.assertIn("12.129472", [hit[3] for hit, _ in normal])
        self.assertEqual(normal[-1][1][8:11], ["359.781", "462.952", "-147.832"])
        again, repeated = self.window(4, "C2", True)
        self.assertEqual(again[-1][0][3:5], ["14.999998", "-7.741056"])
        self.assertEqual([e[3] for e in repeated if e[4] == "store"], ["0x6883ea3"])
        for event_list in live, repeated:
            self.assertEqual(
                [e[3:6] for e in event_list if e[4] == "watch"],
                [["0x658c631", "watch", "0x65e87bb"]],
            )

    def test_late_shadow_reply_after_cell_exit(self):
        folder = self.folder(4)
        rows = samples(folder)
        run, generation, swing = map(int, (folder / "D.used").read_text().split())
        old, away, back = (rows[t] for t in (9712567, 9764461, 9771258))
        self.assertEqual(away[1][7], "0001fbb9")
        self.assertEqual(back[1][7], "000260df")
        self.assertEqual(old[0][13], back[0][13])
        self.assertNotEqual(old[0][14:16], back[0][14:16])
        self.assertEqual(
            [int(row[0][2]) for row in (old, away, back)], [generation, 0, 2]
        )
        gate = Trial(run)
        gate.bind(generation)
        hit = Hit(run, generation, 0x14, 0x1FC43, swing)
        self.assertTrue(gate.arm(hit))
        self.assertTrue(gate.intercept(hit))
        for sample, _ in away, back:
            gate.bind(int(sample[2]))
            self.assertFalse(gate.resolve(hit))
