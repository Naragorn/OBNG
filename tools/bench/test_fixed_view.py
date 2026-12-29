import unittest

import fixed_view as view


class ForestTest(unittest.TestCase):
    def setUp(self):
        self.base = (view.BASE / 'obng-woods-native.txt').read_text()

    def test_control(self):
        flat = (view.BASE / 'obng-woods-flat.txt').read_text()
        for original in (self.base, flat):
            self.assertEqual(view.fixed(original).replace(view.PLACEMENT, ''), original)
            with self.assertRaises(ValueError):
                view.fixed(view.fixed(original))

    def test_modes(self):
        for single in (True, False):
            for capture in (True, False):
                text = view.fixed(self.base, single, capture)
                self.assertIn(f'SinglePassStereo={int(single)}\n', text)
                self.assertEqual(text.count('EyeDumpDivisor=1'), int(capture))
                self.assertEqual(text.count('expect Performance: export'), int(not capture))
                self.assertEqual('ini Performance ' in text, not capture)
                self.assertIn(view.PLACEMENT + view.YAW, text)

    def test_refuse_new_scene_content(self):
        for source in (self.base + view.YAW, self.base.replace(view.YAW, ''),
                       self.base.replace('ini Performance Ring', 'ini Render Ring')):
            with self.assertRaises(ValueError):
                view.fixed(source, eyes=True)
