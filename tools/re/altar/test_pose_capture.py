"""Private synchronized retail, pose and simulation evidence."""

import os
import unittest
from pathlib import Path
from unittest.mock import patch

import test_loop_capture as checks
from pose import delta, records


class Capture(checks.Recording):
    def __init__(self, number):
        self.home = Path(os.environ["ALTAR_POSE"]) / f"trial{number}"
        self.samples, self.view, self.repeated = {}, {}, []
        self.read_rows()
        with (self.home / "AltarLive.bones").open("rb") as stream:
            self.poses = list(records(stream))
        self.events = [
            row.split()
            for row in (self.home / "events.txt").read_text().splitlines()[1:]
        ]

    def peak(self, tick):
        base = max((p for p in self.poses if p.tick < tick), key=lambda p: p.tick)
        following = [p for p in self.poses if 0 < p.tick - tick <= 250]
        if tick - base.tick > 200 or not following:
            raise ValueError("missing samples around cue")
        return max((delta(base, p) for p in following), key=lambda d: d.angle)

    def stops(self, name):
        return [r for r in self.events if r[4] == name]


@unittest.skipUnless(os.getenv("ALTAR_POSE"), "requires private pose captures")
class Playback(unittest.TestCase):
    def check_pose(self, clip, expected):
        self.assertGreater(len(clip.poses), 50)
        self.assertEqual(len({p.origin for p in clip.poses}), 1)
        self.assertEqual(
            len({tuple(clip.samples[p.tick][0][8:11]) for p in clip.poses}),
            113 if clip.home.name == "trial5" else 1,
        )
        self.assertEqual(
            len({tuple(clip.samples[p.tick][1][12:15]) for p in clip.poses}), 1
        )
        health = {}
        for p in clip.poses:
            hour = clip.samples[p.tick][1][4]
            hp = clip.view[p.tick][18]
            self.assertEqual(health.setdefault(hour, hp), hp)
            hit, row = clip.samples[p.tick]
            self.assertEqual(
                (p.host, p.slot, len(p.bones)), (int(hit[15], 16), 0x320, 385)
            )
            self.assertEqual(row[1:4], ["2", "4", "0"])
            self.assertEqual(row[8:12], ["351.000", "512.000", "-147.832", "1"])
            self.assertEqual(
                hit[2:8],
                [
                    "1",
                    "16.000000",
                    "0.000000",
                    ("2" if clip.home.name == "trial3" else "1"),
                    "122.000000",
                    "0.000000",
                ],
            )
        cues = [t for t, v in clip.view.items() if v[6] == "3"]
        self.assertEqual(len(cues), len(expected))
        for t, enabled in zip(cues, expected, strict=True):
            peak = clip.peak(t)
            if enabled:
                self.assertGreater(peak.angle, 40)
                self.assertGreater(peak.distance, 25)
            else:
                self.assertLess(peak.angle, 20)
                self.assertLess(peak.distance, 10)
            seq = int(clip.view[t][5])
            view, packet = clip.delivery(seq)
            repeated, duplicate = clip.delivery(seq + 1)
            self.assertEqual(duplicate, packet)
            self.assertEqual(repeated[6:8], ["1", view[7]])

    def check_source(self, number):
        with patch.dict(os.environ, ALTAR_LOOP=os.environ["ALTAR_POSE"]):
            run = checks.Recording(number)
        checks.LoopCapture.verify_swing(self, run, 4, 1, 5)
        result = checks.LoopCapture.verify_swing(self, run, 9, 4, 4)
        self.assertEqual(result["pose"][0], 15)
        self.assertAlmostEqual(result["loss"], 6.945, places=5)

    def test_flag_zero_and_isolated_reaction(self):
        clip = Capture(1)
        self.check_pose(clip, [False, True, True, False, True])
        self.assertEqual(len(clip.stops("react")), 3)
        self.assertEqual(len(clip.stops("delegate")), 6)
        self.assertEqual([row[6] for row in clip.stops("taken")], ["0"] * 5)

    def test_separate_listeners_and_pawn(self):
        clip = Capture(2)
        self.check_source(2)
        self.check_pose(clip, [False, True, False, True, False])
        modes = ["pawn", "delegates", "pawn", "delegates", "pawn"]
        for stop in ("route", "pawn"):
            self.assertEqual([r[5] for r in clip.stops(stop)], modes)

    def test_refused_queue(self):
        clip = Capture(3)
        self.check_source(3)
        self.check_pose(clip, [False])
        self.assertEqual(len(clip.stops("queue")), 1)
        self.assertFalse(clip.stops("listener"))

    def test_unresolved_listener_pair(self):
        clip = Capture(5)
        self.check_source(5)
        self.check_pose(clip, [False])
        self.assertEqual(len(clip.stops("queue")), 1)
        self.assertFalse(clip.stops("listener"))

    def test_confirmed_cue(self):
        clip = Capture(6)
        self.check_source(6)
        self.check_pose(clip, [True])
        self.assertEqual(len(clip.stops("skip")), 2)
        self.assertEqual(len(clip.stops("queue")), 1)
        self.assertEqual(len(clip.stops("listener")), 1)
        self.assertFalse(clip.stops("pushback"))
        (delivery,) = clip.stops("queue")
        self.assertNotEqual(delivery[-2], delivery[-1])
        self.assertEqual(delivery[9], "2")
        listeners = clip.stops("listener")
        self.assertEqual(listeners[0][6], "0x47d94f0")
        trace = (clip.home / "AltarLive.cue").read_text().splitlines()
        owners = [int(s.split()[5], 16) for s in trace if s.startswith("anim ")]
        self.assertEqual(owners[:2], [0, int(listeners[0][7], 16)])
        (tick,) = [t for t, v in clip.view.items() if v[6] == "3"]
        for r in listeners:
            self.assertEqual(r[2], delivery[2])
            self.assertEqual(int(r[7], 16), int(clip.samples[tick][0][15], 16))
            self.assertEqual((r[8], r[11]), ("1", "0"))
