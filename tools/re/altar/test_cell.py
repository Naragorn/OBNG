"""The diversion list against the pinned image. A drifted build must fail here, not in the game."""

import os
import re
import struct
import unittest
from pathlib import Path

HERE = Path(__file__).parent
SITE = re.compile(
    r"\{ \{ (0x[0-9a-f]+), \{([^}]*)\}, (\d), (0x[0-9a-f]+) \}, reinterpret_cast<void\*>\((\w+)"
)
BASE = 0x140000000


def sites():
    text = (HERE / "CellTrace.inl").read_text()
    for at, code, length, target, name in SITE.findall(text):
        opcode = bytes(int(part, 16) for part in code.split(",") if part.strip())
        yield int(at, 16), opcode, int(length), int(target, 16), name


class Sites(unittest.TestCase):
    def test_list_is_complete(self):
        names = [row[4] for row in sites()]
        self.assertEqual(len(names), 27)
        for name, count in (("fall", 1), ("lost", 2), ("level", 4), ("fade", 5)):
            self.assertEqual(names.count(name), count)
        self.assertEqual(names.count("beforeMove"), 1)
        self.assertEqual(names.count("afterMove"), 1)
        self.assertEqual(names.count("resolve"), 1)
        self.assertEqual(names.count("turn"), 1)
        self.assertEqual(names.count("gauge"), 2)
        for name, count in (("release", 2), ("melee", 2), ("bash", 1), ("spot", 1)):
            self.assertEqual(names.count(name), count)

    @unittest.skipUnless(os.getenv("ALTAR_EXE"), "requires private image")
    def test_original_operands(self):
        from hit import Lab

        lab = Lab(Path(os.environ["ALTAR_EXE"]))
        for at, opcode, length, target, name in sites():
            with self.subTest(site=hex(at), name=name):
                if not length:
                    self.assertEqual(lab.read(BASE + at), BASE + target)
                    continue
                offset = lab.image.offset(BASE + at)
                code = lab.image.data[offset : offset + length + 4]
                self.assertEqual(code[:length], opcode)
                (step,) = struct.unpack("<i", code[length:])
                self.assertEqual(at + length + 4 + step, target)


if __name__ == "__main__":
    unittest.main()
