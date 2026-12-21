"""Join the private source channel, contact trace and independent retail samples."""

import itertools
import math
import os
import struct
import unittest
from pathlib import Path

from loop import BODY, SIZE, TAG, packet, receive, unpack


class Recording:
    def __init__(self, number):
        self.home = Path(os.environ["ALTAR_LOOP"]) / f"trial{number}"
        self.samples = {}
        self.view = {}
        self.repeated = []
        self.read_rows()
        events = (self.home / "events.txt").read_text().splitlines()
        self.events = [s.split() for s in events[1:]]
        self.raw = (self.home / "source/bin/AltarLoop.bin").read_bytes()
        header = (self.home / "AltarLive.private").read_bytes()
        if self.raw[:8] != struct.pack("<I", TAG) + header:
            raise ValueError("mismatched sessions")

    def read_rows(self):
        lines = (self.home / "AltarLive.log").read_text().splitlines()
        views = (self.home / "AltarLive.view").read_text().splitlines()
        for a, b, v in zip(lines[::2], lines[1::2], views, strict=True):
            hit, row, view = a.split(), b.split(), v.split()
            if (
                (len(hit), len(row), len(view)) != (21, 20, 19)
                or hit[0] != "hit"
                or not hit[1] == row[0] == view[0]
            ):
                raise ValueError("unpaired sample")
            tick = int(view[0])
            if tick in self.view:
                if (
                    self.view[tick] != view
                    or self.samples[tick] != (hit, row)
                    or view[5] != "0"
                ):
                    raise ValueError("ambiguous sample")
                self.repeated.append(tick)
            self.samples[tick] = hit, row
            self.view[tick] = view

    def entry(self, seq):
        pos = 8 + (seq - 1) * SIZE
        data = unpack(self.raw[pos : pos + SIZE])
        if data["seq"] != seq:
            raise ValueError("not a completed command")
        data["op"] = struct.unpack_from("<I", self.raw, pos)[0]
        data["body"] = BODY.unpack_from(self.raw, pos + 4)
        return data

    def delivery(self, seq):
        (view,) = [row for row in self.view.values() if int(row[5]) == seq]
        return view, (self.home / f"AltarLive.reply.{seq}").read_bytes()


@unittest.skipUnless(os.getenv("ALTAR_LOOP"), "requires private round-trip captures")
class LoopCapture(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.first = Recording(1)

    def verify_swing(self, run, start, seq, expected):
        before, pending, result, after, repeat = [
            run.entry(index) for index in range(start, start + 5)
        ]
        rows = (before, pending, result, after, repeat)
        self.assertEqual([r["op"] for r in rows], [2, 1, 3, 1, 3])
        self.assertEqual(len({r["tid"] for r in rows}), 1)
        self.assertTrue(all(a["tick"] < b["tick"] for a, b in itertools.pairwise(rows)))
        key = before["key"]
        self.assertEqual(key[-2], before["tick"])
        raw = (run.home / f"contact-{key[-1]}").read_bytes()
        self.assertEqual(receive(raw, key), result["body"])
        self.assertEqual(result["status"], expected)
        self.assertEqual(result["key"], key)
        self.assertAlmostEqual(result["reach"], 84.48, places=4)
        self.assertEqual(before["target"], pending["target"])
        self.assertEqual([r["count"] for r in rows], [0, 0] + [int(expected == 4)] * 3)
        self.assertEqual({r["control"][0] for r in rows}, {43.0})
        self.assertGreater(len({r["control"][1:3] for r in rows}), 1)
        for field in ("key", "body", "count", "status", "pose", "loss"):
            self.assertEqual(result[field], repeat[field])
        arm, request = run.delivery(seq)
        shown, response = run.delivery(seq + 1)
        twice, duplicate = run.delivery(seq + 2)
        local = tuple(map(int, arm[1:5]))
        self.assertEqual(request, packet(local, key, 1))
        self.assertEqual(
            response, packet(local, key, expected, result["pose"], result["loss"])
        )
        self.assertEqual(response, duplicate)
        self.assertEqual(
            [arm[6], shown[6], twice[6]], ["2", "3" if expected == 4 else "1", "1"]
        )
        self.assertEqual(shown[7], twice[7])
        return result

    def test_denial_despite_live_contact(self):
        r = self.verify_swing(self.first, 16, 10, 5)
        self.assertEqual((r["heading"], r["facing"], r["loss"]), (340, 0, 0))
        self.assertEqual(self.first.entry(16)["target"], self.first.entry(20)["target"])

    def test_native_authority_and_early_snapshot(self):
        r = self.verify_swing(self.first, 22, 13, 4)
        self.assertEqual((r["heading"], r["facing"]), (160, 0x1FC43))
        self.assertAlmostEqual(r["loss"], 6.945, places=5)
        self.assertEqual(r["pose"][0], 15)
        later = self.first.entry(27)["target"]
        self.assertEqual(later, self.first.entry(26)["target"])
        self.assertAlmostEqual(math.dist(later[1:3], r["pose"][1:3]), 7.598, places=3)

    def test_no_second_retail_movement_or_damage(self):
        run = self.first
        seen = []
        for tick, (hit, row) in run.samples.items():
            if not 12832960 <= tick <= 12858655:
                continue
            self.assertEqual(row[1:6], ["2", "4", "0", "14.642381668", "6"])
            self.assertEqual(
                hit[2:8], ["1", "16.000000", "0.000000", "1", "122.000000", "0.000000"]
            )
            self.assertEqual(run.view[tick][18], "201.000000")
            seen.append(tuple(map(float, row[8:11])))
        self.assertEqual(
            seen, [(351, 512, -147.832)] * 151 + [(351.208, 497.19, -147.832)] * 107
        )

    def test_delayed_report_after_return(self):
        run = self.first
        self.assertEqual(run.entry(29)["key"], (0,) * 9)
        self.assertEqual(run.view[12865888][2:5], ["0"] * 3)
        self.assertEqual(run.entry(31)["key"][2:7], (2, 20, 2, 0x1FC43, 2))
        stale = run.entry(32)
        self.assertEqual(stale["body"], run.entry(24)["body"])
        self.assertEqual((stale["status"], stale["count"]), (0, 1))
        self.assertEqual(run.entry(31)["target"], run.entry(33)["target"])
        late, data = run.delivery(16)
        self.assertEqual(data, run.delivery(14)[1])
        self.assertEqual(late[2:9], ["2", "2", "2", "16", "1", "1", "5"])
        for tick in (12881660, 12881855, 12882260):
            hit, row = run.samples[tick]
            self.assertEqual(float(hit[3]), 16)
            self.assertEqual(row[8:11], ["351.208", "497.190", "-147.832"])

    def test_one_host_event_and_independent_control(self):
        run = self.first
        self.assertEqual(
            [e[4] for e in run.events],
            [
                "contact",
                "skip",
                "contact",
                "skip",
                "forward",
                "reaction",
                "contact",
                "forward",
                "reaction",
                "pushback",
                "forward",
                "reaction",
                "pushback",
                "end",
            ],
        )
        self.assertEqual(run.events[10][5:7], ["0x1cb99", "0x14"])
        self.assertEqual(float(run.view[12961456][18]), 201)
        self.assertEqual(float(run.view[12961573][18]), 188.5)
        event, host, direct, ordinary = run.events[4:8]
        self.assertEqual(event[5:7], ["0x14", "0x1fc43"])
        self.assertEqual(event[8], "0")
        self.assertEqual(float(event[7]), run.entry(24)["loss"])
        self.assertEqual(host[5], host[6])
        self.assertEqual(direct[5:7], ["0x14", "0x1cb99"])
        self.assertEqual(ordinary[5:7], direct[5:7])
        self.assertEqual(ordinary[8], "1")
        before, after = (run.view[t] for t in (12957359, 12959453))
        self.assertEqual([float(before[12]), float(after[12])], [70, 66.129471])
        self.assertEqual([before[7], after[7]], ["1", "1"])
        self.assertEqual(run.entry(36)["target"], run.entry(37)["target"])

    def test_settled_pair(self):
        run = Recording(2)
        no = self.verify_swing(run, 3, 1, 5)
        yes = self.verify_swing(run, 9, 4, 4)
        self.assertEqual((no["heading"], no["facing"]), (340, 0))
        self.assertEqual((yes["heading"], yes["facing"]), (160, 0x1FC43))
        harness = (run.home / "source/bin/Harness.log").read_text(encoding="latin-1")
        self.assertEqual(harness.count("Altar swing"), 1)
        self.assertIn("Altar swing 2 applied at 2236 HP 16.000000 -> 9.055000", harness)
        self.assertEqual(yes["tick"] - 2236, 49)
        self.assertEqual(yes["pose"][0], 15)
        self.assertEqual(yes["pose"], run.entry(14)["target"])
        for i in (11, 12, 13, 14):
            self.assertEqual(run.entry(i)["target"], yes["pose"])
        seen = []
        for tick, (hit, row) in run.samples.items():
            if not 13355324 <= tick <= 13378314:
                continue
            self.assertEqual(row[1:6], ["2", "4", "0", "14.562027931", "6"])
            self.assertEqual(
                hit[2:8], ["1", "16.000000", "0.000000", "1", "122.000000", "0.000000"]
            )
            self.assertEqual(run.view[tick][18], "201.000000")
            seen.append(tuple(map(float, row[8:11])))
        self.assertEqual(
            seen, [(351, 512, -147.832)] * 56 + [(356.704, 491.985, -147.832)] * 175
        )
        self.assertLess(math.dist(yes["pose"][1:3], seen[-1][:2]), 0.001)
        self.assertEqual(
            [e[4] for e in run.events],
            ["contact", "skip", "contact", "skip", "forward", "reaction", "end"],
        )
        self.assertEqual(run.events[5][5], run.events[5][6])

    def test_retail_divergence_precedes_replay(self):
        run = Recording(2)
        late, data = run.delivery(7)
        self.assertEqual(data, run.delivery(5)[1])
        self.assertEqual(late[2:9], ["2", "2", "2", "7", "1", "1", "2"])
        self.assertLess(13391425, int(late[0]))
        self.assertEqual(run.samples[13391425][0][3], "-50.820488")
        self.assertEqual(run.samples[13391425][0][6], "59.291542")
        self.assertEqual(run.entry(19)["body"], run.entry(11)["body"])
        self.assertEqual(run.entry(19)["status"], 0)
        self.assertEqual(run.entry(20)["target"], run.entry(11)["pose"])
        self.assertEqual(run.entry(20)["count"], 1)

    def test_expired_contact_and_event_only_control(self):
        run = Recording(3)
        self.assertEqual(
            run.repeated, [13617763]
        )  # Identical idle samples before arming.
        no = self.verify_swing(run, 4, 1, 5)
        yes = self.verify_swing(run, 9, 4, 4)
        self.assertEqual(no["facing"], 0x1FC43)
        self.assertEqual(no["tick"] - no["key"][-2], 237)
        self.assertEqual(no["target"], run.entry(9)["target"])
        self.assertEqual(yes["pose"][0], 15)
        self.assertGreater(math.dist(no["target"][1:3], yes["pose"][1:3]), 20)
        self.assertEqual(yes["pose"], run.entry(14)["target"])
        self.assertEqual(
            [e[4] for e in run.events],
            ["contact", "skip", "contact", "skip", "forward", "reaction", "end"],
        )
        self.assertEqual(run.events[5][5], run.events[5][6])
        self.assertEqual(run.events[4][8], "0")
        window = [
            (hit, row)
            for tick, (hit, row) in run.samples.items()
            if 13647364 <= tick <= 13675726
        ]
        self.assertEqual(len(window), 284)
        for hit, row in window:
            self.assertEqual(row[1:6], ["2", "4", "0", "14.526538849", "6"])
            self.assertEqual(
                hit[2:8], ["1", "16.000000", "0.000000", "1", "122.000000", "0.000000"]
            )
            self.assertEqual(row[8:11], ["351.000", "512.000", "-147.832"])
