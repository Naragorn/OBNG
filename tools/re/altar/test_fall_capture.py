"""Retail-only transitions. Never infer a particular writer from the HP delta."""

import os
import unittest
from pathlib import Path

from test_loop_capture import Recording


class Transition(Recording):
    def __init__(self, number):
        self.home = Path(os.environ["ALTAR_POSE"]) / f"trial{number}"
        self.samples, self.view, self.repeated = {}, {}, []
        self.read_rows()
        self.events = [
            row.split()
            for row in (self.home / "events.txt").read_text().splitlines()[1:]
        ]


@unittest.skipUnless(os.getenv("ALTAR_POSE"), "requires private transition captures")
class FallCapture(unittest.TestCase):
    def check_passive(self, run):
        self.assertTrue(all(v[5:8] == ["0", "0", "0"] for v in run.view.values()))
        self.assertFalse(any(run.home.glob("AltarLive.reply.*")))
        self.assertTrue(all(row[16] == "4" for _, row in run.samples.values()))

    def check_detach(self, run):
        report = (run.home / "CrashContext.runtime-xml").read_text()
        self.assertIn(
            "EXCEPTION_ACCESS_VIOLATION reading address 0x0000000000000020", report
        )
        for address in ("3322d6f", "470594e", "4590dbb"):
            self.assertIn("0x0000000140000000 + " + address, report)

    def test_return_without_damage_and_incomplete_third_return(self):
        run = Transition(7)
        self.check_passive(run)
        for k, tick in enumerate([16683355, 16713354, 16734859], start=1):
            hit, row = run.samples[tick]
            self.assertEqual(hit[3:7], ["16.000000", "0.000000", str(k), "122.000000"])
            self.assertEqual(row[6:8], ["000260df"] * 2)
            self.assertEqual(run.view[tick][2:5], [str(k)] * 3)
        hit, row = run.samples[16740252]
        self.assertEqual((row[7], row[14]), ("0001fbb9", "-1180.638"))
        self.assertEqual(run.view[16741657][2:5], ["4", "0", "0"])
        self.assertFalse(run.events)
        self.check_detach(run)

    @unittest.skipUnless(os.getenv("ALTAR_LOOP"), "requires earlier live pair")
    def test_prior_loss_preceded_duplicate(self):
        run = Recording(2)
        hit, lower = run.samples[13390515]
        self.assertEqual((lower[10], lower[14]), ("-972.327", "-1010.295"))
        self.assertEqual(hit[3], "16.000000")
        hit, _ = run.samples[13391425]
        self.assertEqual(hit[3:7], ["-50.820488", "-66.820488", "2", "59.291542"])
        self.assertEqual(run.view[13391425][18], "137.948883")
        self.assertTrue(
            all(v[5] == "0" for t, v in run.view.items() if 13388017 <= t < 13394417)
        )
        self.assertEqual(run.view[13394417][6], "1")

    def test_player_damage_during_dungeon_entry(self):
        run = Transition(8)
        self.check_passive(run)
        send, fall, health = run.events[:3]
        self.assertEqual(send[3:6], ["0x4869741", "send", "0x14"])
        self.assertEqual(send[7], send[8])
        self.assertEqual(send[9], send[10])
        self.assertAlmostEqual(float(send[9]), 1.954980, places=5)
        self.assertEqual(fall[3:8], ["0x6556268", "fall", "0x14", send[6], "0x0"])
        self.assertEqual(fall[9], "0x65a84f0")
        self.assertNotEqual(send[2], fall[2])
        self.assertEqual(fall[2], health[2])
        self.assertEqual(health[3:6], ["0x65a86c1", "health", "0x14"])
        self.assertEqual((health[7], health[9]), ("8", "0x65f7940"))
        self.assertAlmostEqual(float(fall[8]), 161.872360, places=5)
        self.assertEqual(float(fall[8]), -float(health[8]))
        self.assertEqual(run.samples[int(send[1])][1][14], "-2703.518")
        self.assertEqual(run.samples[int(send[1])][1][7], "0001fbb9")
        self.assertEqual(run.view[17011473][18], "201.000000")
        self.assertEqual(run.view[17029691][18], "51.733429")

    def test_idle_controller_does_not_imply_floor_readiness(self):
        run = Transition(8)
        hit, lower = run.samples[17067973]
        self.assertEqual(lower[1:4], ["1", "0", "0"])
        self.assertEqual(lower[5:8], ["6", "000260df", "000260df"])
        self.assertEqual(lower[10], "-2165.346")
        self.assertEqual(lower[14], "-2167.640")
        self.assertEqual(hit[3], "16.000000")
        self.assertEqual(len(run.events), 3)
        self.check_detach(run)

    def test_repeat_player_path_in_a_fresh_mirror(self):
        run = Transition(9)
        self.check_passive(run)
        self.assertEqual(len(run.events), 6)
        for start, tick, timer, amount in [
            (0, 17304950, 1.958180, 162.137283),
            (3, 17353751, 1.958642, 162.175537),
        ]:
            send, fall, health = run.events[start : start + 3]
            self.assertEqual([int(e[1]) for e in (send, fall, health)], [tick] * 3)
            self.assertEqual(
                [e[4] for e in (send, fall, health)], ["send", "fall", "health"]
            )
            self.assertEqual(send[5], "0x14")
            self.assertEqual(send[7], send[8])
            self.assertEqual(send[9], send[10])
            self.assertAlmostEqual(float(send[9]), timer, places=5)
            self.assertEqual(fall[5:8], ["0x14", send[6], "0x0"])
            self.assertEqual(health[5], "0x14")
            self.assertEqual(health[7], "8")
            self.assertAlmostEqual(float(fall[8]), amount, places=5)
            self.assertEqual(float(fall[8]), -float(health[8]))
            self.assertEqual(run.samples[tick][1][7], "0001fbb9")
        self.assertEqual(run.view[17319026][18], "57.643814")
        self.assertEqual(
            run.samples[17347454][0][3:7], ["16.000000", "0.000000", "4", "122.000000"]
        )
