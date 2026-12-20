import struct
import unittest
import zlib

from audit import compiled, records, sources, tokens
from catalog import registrations


def field(tag, data):
    return struct.pack("<4sH", tag, len(data)) + data


def record(tag, data, flags=0):
    return (
        struct.pack(
            "<4sIIII", tag, len(data) + (20 if tag == b"GRUP" else 0), flags, 7, 0
        )
        + data
    )


class AuditTest(unittest.TestCase):
    def test_group_and_compressed_script(self):
        data = (
            field(b"EDID", b"MOOTest\0")
            + field(b"SCTX", b"call Foo")
            + field(b"SCDA", b"1234")
        )
        body = struct.pack("<I", len(data)) + zlib.compress(data)
        esp = record(b"GRUP", record(b"SCPT", body, 0x40000))
        (script,) = sources(records(esp))
        self.assertEqual(
            (script.name, script.source, script.code), ("MOOTest", "call Foo", b"1234")
        )

    def test_reject_truncation(self):
        with self.assertRaises(ValueError):
            list(records(record(b"GRUP", record(b"SCPT", b"123"))[:-1]))
        with self.assertRaises(ValueError):
            list(sources(records(record(b"SCPT", field(b"SCTX", b"x")[:-1]))))
        with self.assertRaises(ValueError):
            compiled(b"\0\x14\x0f\0", 0)

    def test_literals_and_comments(self):
        self.assertEqual(
            tokens('p.GetAV health ; Call x\nPrint "a; Let" Call y'),
            ["p", "getav", "health", "print", "call", "y"],
        )

    def test_opcodes(self):
        # A reference prefix, a statement, a vanilla expression and an xOBSE token.
        args = b" X\x01\x10\0\0X\x02\0\x08\x15\x02\0"
        data = struct.pack("<HHHH", 0x1C, 1, 0x1404, len(args)) + args
        self.assertEqual(compiled(data, 2), {0x1404: 1, 0x1001: 1, 0x1508: 1})

    def test_registrations(self):
        table = """
        g_scriptCommands.Add(&kPaddingCommand);
        // ADD_CMD(Old);
        ADD_CMD_RET (Foo, kRetnType_Form);
        /* ADD_CMD(Deprecated); */
        ImportConsoleCommand("Test");
        """
        self.assertEqual(
            registrations(table),
            {0x1400: "PaddingCommand", 0x1401: "Foo", 0x1402: "con_Test"},
        )


class OperandTest(unittest.TestCase):
    def test_axis_is_not_a_command(self):
        args = b" X\x06\x10\x03\0\x01\0X X\x1d\x14\x05\0\x01\0f\x14\0"
        self.assertEqual(
            compiled(struct.pack("<HH", 21, len(args)) + args, 0),
            {0x1006: 1, 0x141D: 1},
        )


class MatrixTest(unittest.TestCase):
    def test_dependency_beyond_first_hop(self):
        from report import complete

        graph = {"a": {"b"}, "b": {"c"}, "c": set(), "d": {"e"}, "e": {"d"}}
        self.assertEqual(complete(graph, {"a", "b", "d", "e"}), {"d", "e"})

    def test_empty_and_unknown_opcode(self):
        from report import discrepancies

        with self.assertRaises(KeyError):
            discrepancies([], {42: 1}, {}, {})
        self.assertEqual(discrepancies([], {}, {}, {}), ({}, {}))

    def test_graph_cycle_and_shared_target(self):
        from report import closure

        graph = {"a": {"b", "c"}, "b": {"c"}, "c": {"a"}, "d": set()}
        self.assertEqual(closure(graph, {"a"}), {"a", "b", "c"})
        with self.assertRaises(KeyError):
            closure(graph, {"x"})

    def test_direct_and_menu_callbacks(self):
        from report import callbacks

        source = """
        ; SetEventHandler "OnFoo" Ignored
        SetEventHandler "OnAlarm Trespass" Main ref::player
        set myfunction to Foo
        SetMenuEventHandler "OnClick" myfunction 1023 43
        """
        self.assertEqual(
            list(callbacks(source)),
            [("OnAlarm Trespass", "main"), ("OnClick 1023 43", "foo")],
        )

    def test_matching(self):
        from report import discrepancies

        # Alias collisions and compiler helpers.
        names = {1: "Foo", 2: "Foo", 3: "Internal_PushExecutionContext"}
        self.assertEqual(
            discrepancies(["foo"], {1: 1, 3: 1}, names, {"foo": "foo"}), ({}, {})
        )
        self.assertEqual(discrepancies([], {1: 1}, names, {}), ({"foo": 1}, {}))

    def test_unpaired_script(self):
        with self.assertRaises(ValueError):
            list(sources(records(record(b"INFO", field(b"SCDA", b"1234")))))


class InventoryTest(unittest.TestCase):
    def test_batch_comments_and_stages(self):
        from inventory import batch

        stats, stages = batch(
            'set a to sv_Construct "x; GetFormFromMod"\n;setstage moo 4\nSetStage MOO 7'
        )
        self.assertEqual(stages, {7: 1})
        self.assertEqual(stats, {"set": 1, "sv_construct": 1, "setstage": 1})

    def test_entry_points(self):
        from inventory import links

        recs = [
            ("ACTI", 1, field(b"SCRI", struct.pack("<I", 15))),
            ("SCPT", 15, field(b"SCRO", struct.pack("<I", 5))),
        ]
        attached, refs, conditions = links(recs, {15: "bar"})
        self.assertEqual(attached["ACTI"], {"bar"})
        self.assertEqual(refs[15], {5})
        self.assertFalse(conditions)


class EvidenceTest(unittest.TestCase):
    def test_extended_source(self):
        text = b" " * 85000 + b"Call Main"
        body = field(b"XXXX", struct.pack("<I", len(text))) + field(b"SCTX", b"") + text
        (s,) = sources([("SCPT", 1, body)])
        self.assertEqual(tokens(s.source), ["call", "main"])

    def test_reference_outside_header(self):
        args = b"X\x02\0\x08\x15\x02\0"
        self.assertEqual(compiled(struct.pack("<HH", 21, len(args)) + args, 1), {})

    def test_scro_is_local_to_each_fragment(self):
        body = b"".join(
            field(b"SCHR", bytes(20))
            + field(b"SCDA", b"1234")
            + field(b"SCTX", b"test")
            + field(b"SCRO", struct.pack("<I", i))
            for i in [3, 5]
        )
        fragments = list(sources([("QUST", 1, body)]))
        self.assertEqual([s.refs for s in fragments], [{3}, {5}])

    def test_master_overlap(self):
        from inventory import overlap

        base = record(b"WEAP", b"")
        altar = record(b"TES4", field(b"MAST", b"Oblivion.esm\0")) + base
        self.assertEqual(
            list(overlap({7, 20}, base, altar)), [("WEAP", 1, 1), ("unresolved", 1, 0)]
        )

    def test_unknown_master_order(self):
        from inventory import overlap

        with self.assertRaises(ValueError):
            list(overlap({7}, b"", record(b"TES4", field(b"MAST", b"Another.esm\0"))))


if __name__ == "__main__":
    unittest.main()
