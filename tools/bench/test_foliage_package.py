"""Check the slot-only package editor without distributing any game data."""

from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import foliage_package as trial


def field(name):
    return name.encode('ascii').ljust(256, b'\0')


def package(items):
    body = b''.join(field(key) + struct.pack('<I', len(code)) + code for key, code in items)
    return struct.pack('<III', 100, len(items), len(body)) + body


class FoliagePackageTest(unittest.TestCase):
    def test_move_alpha_keep_every_colour_operation(self):
        # Indices stand in for tokens. No instruction other than the two shadow
        # lookups may be replaced, and both must keep their original operands.
        words = tuple(range(163))
        actual = trial.grass(words)
        begin = actual.index(trial.NONZERO[0])
        self.assertEqual(actual[:103], words[:99] + words[107:111])
        self.assertEqual(actual[103:116], words[137:141] + words[145:150] + words[155:159])
        self.assertEqual(actual[116:begin], trial.derivatives(0, 101) + trial.derivatives(1, 105))
        self.assertEqual(actual[begin:begin+3], trial.NONZERO)
        self.assertEqual(actual[begin+3:begin+15], (0x0500005D, 100, 101, 102, 0x80E40003, 0x80E40004,
                                                  0x0500005D, 104, 105, 106, 0x80E40005, 0x80E40006))
        self.assertEqual(actual[begin+15:-5], words[111:137] + words[141:145] + words[150:155])
        self.assertEqual(actual[-5:], trial.END_IF + words[159:])

    def test_leaf_branches_after_read_before_rgb(self):
        words = tuple(range(74))
        result = trial.leaf(words)
        self.assertEqual(result[:37], words[:37])
        self.assertEqual(result[37:43], (0x05000051, 0xA00F0000, 0, 0, 0, 0))
        self.assertEqual(result[43:], words[37:53] + trial.NONZERO + words[53:70] + trial.END_IF + words[70:])

    def test_header_name_and_size_validation(self):
        data = package([('X', b'abcd')])
        self.assertEqual(list(trial.programs(data)), [(field('X'), b'abcd')])
        for bad in (b'', data[:-1], data + b'!', package([]), package([('X', b'abc')]),
                    struct.pack('<III', 100, 1, 0), struct.pack('<III', 100, 1, 264) + bytes(264)):
            with self.assertRaises(ValueError):
                list(trial.programs(bad))
        with self.assertRaises(ValueError):
            trial.rewrite(trial.LEAF, b'unknown')
        with self.assertRaises(ValueError):
            trial.build(data, {trial.GRASS})

    def test_change_only_a_named_program_even_with_identical_bytes(self):
        item = (trial.LEAF, b'abcd')
        source = package([item, ('unchanged', item[1])])
        with patch.object(trial, 'STOCK', trial.digest(source)), patch.object(trial, 'rewrite', return_value=b'12345678'):
            output = trial.build(source, {trial.LEAF})
            self.assertEqual(list(trial.programs(output)), [(field(trial.LEAF), b'12345678'), (field('unchanged'), b'abcd')])
            for bad in (set(), {'unchanged'}, {trial.GRASS}):
                with self.assertRaises(ValueError):
                    trial.build(source, bad)
            duplicate = package([item, item])
            with patch.object(trial, 'STOCK', trial.digest(duplicate)), self.assertRaises(ValueError):
                trial.build(duplicate, {trial.LEAF})

    def test_no_overwrites(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(trial, 'build', return_value=b'changed'):
            root = Path(folder)
            original = root / trial.PACKAGE
            original.write_bytes(b'original')
            with self.assertRaises(FileExistsError):
                trial.write_trial(root, root, {trial.LEAF})
            self.assertEqual(original.read_bytes(), b'original')
            (root / 'extra').touch()
            with self.assertRaises(ValueError):
                trial.write_trial(root, root / 'copy', {trial.LEAF})
