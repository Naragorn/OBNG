from dataclasses import replace
from pathlib import Path
import unittest
from unittest.mock import patch

import controls
import frames
import shader_trials as trial


class ShaderTrialTest(unittest.TestCase):
    def setUp(self):
        self.target = 'shaderpackage017.sdp'
        self.stock = {self.target: 'a', 'other': 'b'}
        self.test = {self.target: 'c', 'other': 'b'}
        self.config = controls.Controls('script', 'save', (), 'device', 'mode', (), (), 15000000)
        self.original = (None, None, self.config)
        self.obng = ('dll', controls.Preset('ini', (), 0), self.config)
        self.rows = [self.original, self.obng, self.obng]
        self.data = [self.stock, self.stock, self.test]

    def test_inventory(self):
        note = "- Data: the slot's Shaders linked to /test dir, not the player's\n"
        hashes = {f'shaderpackage{i:03}.sdp': 'a' * 64 for i in range(1, 20)}
        line = ''.join(f'{value}  /test dir/{name}\n' for name, value in hashes.items())
        self.assertEqual(trial.packages(note, line), hashes)
        with self.assertRaises(ValueError):
            trial.packages(note, line.partition('\n')[2])
        for summary, content in [(note * 2, line), ('', line), (note, ''), (note, line * 2),
                                 (note, line[1:]), (note, line.replace('dir', 'elsewhere')),
                                 (note.replace('Shaders', 'Meshes'), line), (note, line.replace('sdp', 'dll'))]:
            with self.assertRaises(ValueError):
                trial.packages(summary, content)

    def test_both_orders(self):
        for rows, manifests in [(self.rows, self.data), (self.rows + self.rows[::-1], self.data + self.data[::-1])]:
            self.assertEqual(trial.validate(rows, manifests, self.target), ('a', 'c'))
        bad = [('new', self.obng[1], self.config), ('dll', replace(self.obng[1], index=1), self.config),
               ('dll', self.obng[1], replace(self.config, power=12000000)), self.original]
        for c in bad:
            with self.assertRaises(ValueError):
                trial.validate(self.rows[:2] + [c], self.data, self.target)
        for manifests in [self.data[:2], self.data[::-1], [self.stock] * 3, self.data[:2] + [{self.target: 'd'}],
                          self.data[:2] + [dict(self.test, other='different')]]:
            with self.assertRaises(ValueError):
                trial.validate(self.rows, manifests, self.target)
        with self.assertRaises(ValueError):
            trial.validate(self.rows * 2, self.data * 2, self.target)
        with self.assertRaises(ValueError):
            trial.report([Path('a'), Path('b'), Path('a')], self.target, False)

    def test_interrupted_desktop(self):
        marks = {'forest': 1, 'finish': 9}
        for menu in (None, 4, 6, 9):
            rows = [frames.Frame(t, t, 0, 0, int(t == menu)) for t in range(1, 11)]
            with patch.object(frames, 'read_run', return_value=(1, rows, marks, '1280x800')):
                if menu:
                    with self.assertRaisesRegex(ValueError, 'missing or interrupted'):
                        trial.measurements(None, '', True, 'forest:finish')
                else:
                    self.assertEqual(trial.measurements(None, '', True, 'forest:finish'), ([1000] * 5, None))

    def test_require_90_hz_and_both_scene_passes(self):
        with patch.object(Path, 'read_text', return_value='summary'), \
                patch.object(trial.stereo, 'headset', return_value=('stand-in', 72)) as headset, \
                patch.object(trial.stereo, 'read_capture', return_value=()), \
                patch.object(trial.stereo, 'measure_windows', return_value=(1, {}, 21)) as windows:
            with self.assertRaisesRegex(ValueError, '90 Hz'):
                trial.measurements(Path('slot'), '', False, 'forest:finish')
            headset.return_value = ('stand-in', 90)
            with self.assertRaisesRegex(ValueError, 'dual rendering'):
                trial.measurements(Path('slot'), '', False, 'forest:finish')
            windows.return_value = (2, {'interval': [14], 'scene_pass.gpu': [11]}, 21)
            self.assertEqual(trial.measurements(Path('slot'), '', False, 'forest:finish'), ([14], [11]))
