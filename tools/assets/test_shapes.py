import hashlib
import unittest

import archive
import shapes
from test_archive import fixture


class TestShapes(unittest.TestCase):
    def test_aliases_share_one_record_and_ambiguous_offsets_are_rejected(self):
        record = (1000, 256, "a" * 64)
        self.assertEqual(shapes.unique([record, record]), [record])
        with self.assertRaises(ValueError):
            shapes.unique([record, (1000, 512, "b" * 64)])

    def test_only_unique_selected_uncompressed_meshes(self):
        blob = fixture()
        entry, = archive.entries(blob)
        row = dict(source=shapes.RESOURCE, path=entry.name, reason="ok", drawCandidates=1, copies=1)
        original = blob.getvalue()
        rows = list(shapes.records(blob, [row]))
        self.assertEqual(rows, [(entry.offset, entry.length, hashlib.sha256(b"source").hexdigest())])
        self.assertEqual(blob.getvalue(), original)
        for reject in (dict(copies=2), dict(source="Other.bsa"), dict(reason="animated"),
                       dict(drawCandidates=0), dict(path="meshes/other.nif")):
            self.assertEqual(list(shapes.records(blob, [row | reject])), [])
        self.assertEqual(list(shapes.records(fixture(default=True), [row])), [])
