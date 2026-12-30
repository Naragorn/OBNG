import unittest

import render_probe as probe


class BuilderTest(unittest.TestCase):
    def test_scopes_require_unique_definition_and_never_a_declaration(self):
        src = 'void draw();\nvoid draw(\n int arg)\n{\n}\n'
        scoped = probe.inject(src, 'draw(', 'Skin')
        self.assertIn('{\n    render_cost::Scope measured(render_cost::Skin);', scoped)
        self.assertEqual(scoped.count('measured'), 1)
        for invalid in [src + src, 'void draw();', 'void redrawn() {}']:
            with self.assertRaises(ValueError):
                probe.inject(invalid, 'draw(', 'Skin')

    def test_refuse_new_input_and_missing_anchor(self):
        with self.assertRaises(ValueError):
            probe.verified(b'x', 'new')
        with self.assertRaises(ValueError):
            probe.after('two two', 'two', 'one')

    def test_reviewed_sources_and_only_those(self):
        import hashlib
        inputs = (b'first', b'second')
        digests = tuple(hashlib.sha256(data).hexdigest() for data in inputs)
        for data in inputs:
            self.assertEqual(probe.verified(data, digests), data.decode())
        with self.assertRaises(ValueError):
            probe.verified(b'second ', digests)

    def test_current_classic_draws_accept_both_measurements(self):
        src = probe.REPO / 'plugin/src/RouteStereoDraw.cpp'
        scoped = probe.decorate(src, probe.CLASSIC['RouteStereoDraw'])
        combined = probe.classic_slots(scoped)
        for stage in ('Plain', 'Skin'):
            self.assertEqual(combined.count(f'render_cost::Scope measured(render_cost::{stage});'), 1)
        self.assertEqual(combined.count('render_cost::SlotTime slotCost('), 9)

    def test_both_classic_probe_modes_cover_current_render_sources(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory
        src = probe.REPO / 'plugin/src'
        for slots in (False, True):
            with TemporaryDirectory() as folder:
                out = Path(folder)
                (out/'StepHooks.cpp').write_bytes((src/'StepHooks.cpp').read_bytes())
                probe.classic(src, out, slots)
                draw = (out/'DrawInstancing.cpp').read_text()
                self.assertEqual(draw.count('render_cost::Scope measured(render_cost::List);'), 1)
                route = (out/'RouteStereoDraw.cpp').read_text()
                self.assertEqual(route.count('render_cost::SlotTime slotCost('), 9 if slots else 0)

    def test_native_link_preserves_archive_and_replaces_objects(self):
        cmd = ': && cc -o Oblivion fps.o libNiMain.a libBSShader.a && deploy'
        swap = {'fps.o': '/f.o', 'CMakeFiles/NiMain.dir/src/a.o': '/a.o'}
        args = probe.link(cmd, swap, '/out')
        self.assertEqual(args, ['cc', '-o', '/out', '/f.o', '/a.o', 'libNiMain.a', 'libBSShader.a'])
        with self.assertRaises(ValueError):
            probe.link(cmd, {'unknown.o': '/other.o'}, '/out')


class StateTests(unittest.TestCase):
    def test_native_state_probe_runs_outside_existing_timer(self):
        src = 'HRESULT VulkanDevice::SetTexture(DWORD a)\n{\n    API_TIMER;\n}\n'
        text = probe.add_states(src, expected=1)
        self.assertIn('render_cost::State<3>', text)
        self.assertLess(text.index('render_cost::State'), text.index('API_TIMER;'))
        self.assertEqual(text.count('API_TIMER;'), 1)
        with self.assertRaises(ValueError):
            probe.add_states(src, expected=2)


class ShaderTests(unittest.TestCase):
    def test_shader_call_stays_a_single_expression(self):
        src = 'unsigned x = pkShader->SetupTransformations(mesh,\n data);'
        found = probe.observe_shader(src, 13, 'SetupTransformations', 1)
        self.assertIn('render_cost::timed(13,', found)
        self.assertEqual(found.count('pkShader->SetupTransformations('), 1)
        self.assertTrue(found.endswith(';'))
        with self.assertRaises(ValueError):
            probe.observe_shader(src, 13, 'SetupTransformations', 2)
