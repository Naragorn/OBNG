import unittest
from pathlib import Path

import combat_probe as probe


class ProbeTest(unittest.TestCase):
    def test_detection_is_extra_instrumentation_only(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = 'Oblivion/AI/HighProcess.cpp'
        original = (src / name).read_bytes()
        with self.assertRaises(ValueError):
            probe.checked_source(original + b' ', name, detection=True)
        instrumented = probe.checked_source(original, name, detection=True)
        self.assertEqual(instrumented.count('detection_probe::Observe('), 1)
        self.assertIn('detection_probe::Observe(', instrumented.split('    return pState;', 1)[0])
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        self.assertNotIn('detection_probe', probe.checked_source(fps, 'FpsUnlock.cpp'))
        self.assertEqual(
            probe.checked_source(fps, 'FpsUnlock.cpp', detection=True).count('detection_probe::Step('), 1
        )

    def test_pinned_capture_columns(self):
        source = Path(__file__).resolve().parents[3] / 'viblivion/src/FpsUnlock.cpp'
        if not source.exists():
            self.skipTest('private fork is absent')
        cpp = probe.checked_source(source.read_bytes(), 'FpsUnlock.cpp')
        self.assertIn('in_world,pc,total', cpp)
        self.assertIn('%d,%d,%d\\n', cpp)
        self.assertIn('GetPCTargetCount(), CombatController::GetCombatantCount()', cpp)

    def test_require_exact_input(self):
        with self.assertRaises(ValueError):
            probe.checked_source(b'unrelated file', 'FpsUnlock.cpp')

    def test_keep_build_and_post_build_steps_untouched(self):
        cmd = (
            ': && clang++ -Xlinker --dependency-file=link.d first.o second.o '
            '-o Oblivion -Xlinker --foo && sh post.sh'
        )
        flags = probe.link_args(cmd, {'first.o': 'frames.o', 'second.o': 'settings.o'}, '/tmp/probe')
        self.assertEqual(flags, ['clang++', 'frames.o', 'settings.o', '-o', '/tmp/probe', '-Xlinker', '--foo'])

    def test_refuse_mismatched_build(self):
        for line in (
            ': && clang++ first.o -o Oblivion && post',
            ': && clang++ first.o first.o second.o -o Oblivion && post',
            ': && clang++ first.o second.o -o Other && post',
        ):
            with self.assertRaises(ValueError):
                probe.link_args(line, {'first.o': 'frames.o', 'second.o': 'settings.o'}, '/tmp/probe')

    def test_no_dependency_writes(self):
        cmd = 'clang++ -O2 -MD -MF obj.d -o obj.o -c /src/input.cpp'
        args, original = probe.compile_args(cmd, 'probe.o')
        self.assertEqual(original, 'obj.o')
        self.assertEqual(args, ['clang++', '-O2', '-o', 'probe.o', '-c', '-x', 'c++', '-'])
