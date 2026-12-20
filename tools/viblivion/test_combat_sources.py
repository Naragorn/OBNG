import unittest

import combat_sources as sources


class ComparisonTest(unittest.TestCase):
    def test_select_whole_definition_including_nested_blocks(self):
        definition = 'bool Actor::Check(int n)\n{\n    if (n)\n    {\n        return true;\n    }\n    return false;\n}'
        source = '// Actor::Check(int n)\n' + definition + '\nvoid Actor::CheckExtra()\n{\n}\n'
        self.assertEqual(sources.definition(source.replace('\n', '\r\n'), 'Actor::Check'), definition)
        self.assertNotEqual(sources.definition(source.replace('true', 'false'), 'Actor::Check'), definition)

    def test_refuse_missing_incomplete_or_ambiguous_definition(self):
        definition = 'void Actor::Check()\n{\n}'
        for text in ['', definition[:-1], definition + '\n' + definition, 'void Actor::Check();']:
            with self.assertRaises(ValueError):
                sources.definition(text, 'Actor::Check')
