import unittest
from pathlib import Path

import combat_probe as probe


class ProbeTest(unittest.TestCase):
    def test_combat_stop_uses_only_the_actor_ally_phase(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = 'Oblivion/AI/Actor.cpp'
        data = (src / name).read_bytes()
        code = probe.checked_source(data, name, stop=True)
        self.assertIn('ObngStopBegin(SpectatorEventsRunning, this)', code)
        self.assertIn('ObngStopObserve(', code)
        self.assertIn('if (pallies && ObngStopChecking())', code)
        self.assertIn('else if (pallies)', code)
        self.assertEqual(code.count('->CheckRemoveAlly(this);'), data.count(b'->CheckRemoveAlly(this);'))
        self.assertIn('ObngStopEnd();', code)
        self.assertEqual(
            code.rsplit('delete palliesHead;', 1)[1].split('peventlist =', 1)[1],
            data.decode().split('delete palliesHead;')[1].split('peventlist =', 1)[1],
        )
        live = probe.checked_source(data, name, stop=True, game=True)
        self.assertIn('ObngStopBegin(', live)
        self.assertNotIn('ObngStopObserve', live)
        self.assertNotIn('ObngStopEnd', live)
        with self.assertRaises(ValueError):
            probe.checked_source(data + b' ', name, stop=True)
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        self.assertIn('iCombatStop:General', probe.checked_source(fps, 'FpsUnlock.cpp', stop=True))
        live_fps = probe.checked_source(fps, 'FpsUnlock.cpp', stop=True, game=True)
        mark = live_fps.split('void FpsUnlock::ProfMark(int aiMark)')[1]
        self.assertLess(mark.index('ObngStopStep('), mark.index('!bProfilePhases'))
        self.assertIn('iCombatStop("iCombatStop:General", 1)', live_fps)

    def test_lookup_preserves_native_cleanup_and_checks_revision(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = 'Oblivion/AI/SpectatorPackage.cpp'
        data = (src / name).read_bytes()
        with self.assertRaises(ValueError):
            probe.checked_source(data + b' ', name, lookup=True)
        code = probe.checked_source(data, name, lookup=True)
        self.assertEqual(code.count('oblookup::Scope '), 1)
        self.assertEqual(code.count('oblookup::Inspect('), 1)
        self.assertIn('RemoveEvent(pevent)', code)
        self.assertIn('NativeCombatLookup.h', code)
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        self.assertIn('iCombatLookup', probe.checked_source(fps, 'FpsUnlock.cpp', lookup=True))

    def test_breakdown_is_separate_and_pinned(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        for name, points in probe.POINTS.items():
            data = (src / name).read_bytes()
            with self.assertRaises(ValueError):
                probe.checked_source(data + b' ', name, breakdown=True)
            code = probe.checked_source(data, name, breakdown=True)
            self.assertEqual(code.count('obcost::Scope '), len(points))
            self.assertNotIn('dc64::', code)
        posix = (src / probe.POSIX).read_bytes()
        self.assertIn('obcost::Lock(', probe.checked_source(posix, probe.POSIX, breakdown=True))
        self.assertEqual(probe.checked_source(posix, probe.POSIX), posix.decode())
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        self.assertIn('obcost::Step(', probe.checked_source(fps, 'FpsUnlock.cpp', breakdown=True))

    def test_scoped_cache_and_invalidation(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        data = (src / probe.PROCESS).read_bytes()
        cached = probe.checked_source(data, probe.PROCESS, cache=True)
        self.assertIn('dc64::Scope', cached.split('bool HighProcess::RunDetection(')[1].split('return false;')[0])
        self.assertEqual(cached.count('dc64::Lookup('), 1)
        self.assertEqual(cached.count('dc64::Invalidate('), 6)
        self.assertNotIn('detection_probe::Observe', cached)
        with self.assertRaises(ValueError):
            probe.checked_source(data, probe.PROCESS, detection=True, cache=True)
        with self.assertRaises(ValueError):
            probe.checked_source(data + b' ', probe.PROCESS, cache=True)
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        game = probe.checked_source(fps, 'FpsUnlock.cpp', cache=True, game=True)
        self.assertIn('iDetectionCache:General', game)
        self.assertIn('dc64::Step', game)
        self.assertNotIn('in_world,pc,total', game)
        self.assertIn('in_world,pc,total', probe.checked_source(fps, 'FpsUnlock.cpp', cache=True))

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
        self.assertEqual(probe.checked_source(fps, 'FpsUnlock.cpp', detection=True).count('detection_probe::Step('), 1)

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
        cmd = ': && clang++ -Xlinker --dependency-file=link.d first.o second.o -o Oblivion -Xlinker --foo && sh post.sh'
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
