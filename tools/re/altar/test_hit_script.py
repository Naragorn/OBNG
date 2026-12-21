"""Confirm the identity of the quest actor and his script in the private master."""

import hashlib
import os
import struct
import unittest
from pathlib import Path

from tools.re.moo.audit import fields, records


class HitScript(unittest.TestCase):
    master = "ALTAR_ESM"

    def setUp(self):
        if not os.getenv(self.master):
            self.skipTest("requires " + self.master)

    def record(self, offset, expected_tag, expected_id):
        with Path(os.environ[self.master]).open("rb") as file:
            file.seek(offset)
            header = file.read(20)
            size = struct.unpack_from("<I", header, 4)[0]
            self.assertLess(size, 65536)
            tag, form, body = next(records(header + file.read(size)))
        self.assertEqual((tag, form), (expected_tag, expected_id))
        return list(fields(body))

    def test_on_hit_script(self):
        placed = self.record(0x1E29B5C, "ACHR", 0x1FC43)
        base = self.record(0xB2EB78, "NPC_", 0x25200)
        script = self.record(0x300DAC, "SCPT", 0x32AE0)
        self.assertEqual(int.from_bytes(dict(placed)[b"NAME"], "little"), 0x25200)
        self.assertEqual(int.from_bytes(dict(base)[b"SCRI"], "little"), 0x32AE0)
        refs = [int.from_bytes(v, "little") for k, v in script if k == b"SCRO"]
        self.assertEqual(refs[1], 0x14)
        code = dict(script)[b"SCDA"]
        self.assertEqual(
            hashlib.sha256(code).hexdigest(),
            "e6ee109f2203e9c4cdb026d0d7eb280e865e4b7d3cdf700040723c36a26cb888",
        )
        # The last block has a player reference, a health comparison and ForceAV.
        self.assertEqual(struct.unpack_from("<HHH", code, -63), (16, 11, 8))
        self.assertEqual(struct.unpack_from("<HH", code, -50), (2, 0x1017))
        self.assertEqual(struct.unpack_from("<HHHH", code, -34), (0x100E, 4, 1, 8))
        self.assertEqual(int(code[-25:-23]), 15)
        self.assertEqual(code[-22], ord("<"))
        self.assertEqual(struct.unpack_from("<HHHH", code, -21), (0x110E, 9, 2, 8))
        self.assertEqual(struct.unpack_from("<I", code, -12)[0], 15)

    def test_control_is_brother_piner(self):
        placed = dict(self.record(0x1071347, "ACHR", 0x1CB97))
        base = dict(self.record(0xB34B39, "NPC_", 0x223AD))
        self.assertEqual(int.from_bytes(placed[b"NAME"], "little"), 0x223AD)
        self.assertEqual(base[b"EDID"].rstrip(b"\0"), b"BrotherPiner")

    def test_control_is_prior_maborel(self):
        placed = dict(self.record(0x107129E, "ACHR", 0x1CB99))
        base = dict(self.record(0xB34ECE, "NPC_", 0x223AB))
        self.assertEqual(int.from_bytes(placed[b"NAME"], "little"), 0x223AB)
        self.assertEqual(base[b"EDID"].rstrip(b"\0"), b"PriorMaborel")


class SourceScript(HitScript):
    master = "ALTAR_NATIVE_ESM"
