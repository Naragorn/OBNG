from pathlib import Path
import tempfile
import unittest

import analyze
from test_archive import fixture


class AnalyzerTests(unittest.TestCase):
    def test_profile_keeps_trailing_spaces_and_deduplicates_wildcard_matches(self):
        names = ["Base.bsa", "Better Cities - Resources.bsa", "Better CitiesMisc.bsa",
                 "Unused.bsa", "Other - test.bsa", "Extra.bsa"]
        ini = "[Archive]\nsARCHIVELIST=Base.BSA, Missing.bsa\n"
        plugins = "#Unused.esp\nBetter Cities .esp\nOther.esp\nOther - test.esp\nExtra.esm\n"
        result = analyze.select_archives(names, ini, plugins)
        self.assertEqual(result["selected"], [names[0], names[1], names[4]])
        self.assertEqual(result["missing"], ["Missing.bsa"])
        self.assertEqual(result["matches"], 4)
        self.assertEqual(result["excluded"], [names[2], names[3], names[5]])
        self.assertFalse(analyze.select_archives(names, ini + "bUseArchives=0\n", plugins)["selected"])
        with self.assertRaises(ValueError):
            analyze.select_archives(names, "[Archive]\n", plugins)

    def test_unselected_bsa_does_not_inflate_conflicts(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("active.bsa", "inactive.bsa"):
                (root / name).write_bytes(fixture().getvalue())
            rows = analyze.inventory(root, lambda *_: {"reason": "ok"}, {"active.bsa"})
            self.assertEqual([(r["source"], r["copies"]) for r in rows], [("active.bsa", 1)])

    def test_validated_copies_are_counted_separately_from_duplicates(self):
        rows = [{"source": "loose", "path": "meshes/a.nif", "reason": "ok",
                 "copies": 1, "duplicates": 2, "compacted": 1, "bytesSaved": 40}]
        result = analyze.summary(rows)
        self.assertEqual(result["entries"]["compacted"], 1)
        self.assertEqual(result["uncontested"]["bytesSaved"], 40)

    def test_large_dds_still_uses_only_the_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "Textures").mkdir()
            with (root / "Textures/atlas.dds").open("wb") as file:
                file.truncate(128 * 1024 * 1024)
            rows = analyze.inventory(root, lambda _, data, size: {"reason": "pass", "read": len(data)})
            self.assertEqual(rows[0].get("read"), 128)

    def test_conflicts_have_no_assumed_winner(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "Meshes").mkdir()
            (root / "Meshes/Tree.NIF").write_bytes(b"loose")
            (root / "A.bsa").write_bytes(fixture(b"archived").getvalue())
            (root / "B.BSA").write_bytes(fixture(b"third", default=True).getvalue())
            before = {p: p.read_bytes() for p in root.rglob("*") if p.is_file()}
            visits = []

            def inspect(path, data, size):
                visits.append((path, data, size))
                return {"reason": "ok", "duplicates": 2}

            rows = analyze.inventory(root, inspect)
            self.assertEqual(len(rows), 3)
            self.assertEqual({r["copies"] for r in rows}, {3})
            self.assertEqual({r["path"] for r in rows}, {"meshes/tree.nif"})
            self.assertEqual({x[1] for x in visits}, {b"loose", b"archived", b"third"})
            self.assertEqual(analyze.summary(rows)["uncontested"]["duplicates"], 0)
            self.assertEqual(before, {p: p.read_bytes() for p in root.rglob("*") if p.is_file()})

    def test_bad_archive_does_not_stop_inventory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "A.bsa").write_bytes(b"no")
            (root / "B.bsa").write_bytes(fixture().getvalue())
            rows = analyze.inventory(root, lambda *_: {"reason": "ok", "drawCandidates": 3})
            self.assertEqual(len(rows), 2)
            result = analyze.summary(rows)
            self.assertEqual(result["uncontested"]["drawCandidates"], 3)
            self.assertEqual(result["errors"], 1)

    def test_dds_header_is_enough_for_screening(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "Textures").mkdir()
            (root / "Textures/one.dds").write_bytes(bytes(16384))
            (root / "Textures/readme.txt").write_bytes(b"skip")
            (root / "B.bsa").write_bytes(fixture(bytes(16384), True, filename=b"two.dds", folder=b"textures").getvalue())
            rows = analyze.inventory(root, lambda path, data, size: {"reason": "ok", "count": (len(data), size)})
            self.assertEqual([r["count"] for r in rows], [(128, 16384)] * 2)
