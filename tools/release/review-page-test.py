#!/usr/bin/env python3
"""Checks of tools/release/review-page.py and the pages built on it (plugins-review-page.py, plugin-charts.py's tables):
the pages are English (Nadi 2026-12-06), numbers with a decimal point, the table's rows and headers."""
import importlib.util, os, re
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('review_page', os.path.join(HERE, 'review-page.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


check(m.number(11.06) == '11.1' and m.number(85.4, 0) == '85' and m.number(0.25, 2) == '0.25', 'numbers with a decimal point')

side = lambda fps, work, late, low: {'mean': {'standing': {'fps': fps, 'work_median': work, 'late_percent': late, 'low1_fps': low}}}
numbers = {'harbour': {'title': 'Anvil harbour', 'stretches': ['standing'], 'sides': {'alone': side(70.2, 12.4, 21.5, 50), 'obng': side(89.9, 8.1, 0.4, 80)}},
           'market': {'title': 'Market', 'stretches': ['standing'], 'sides': {'alone': side(80, 10, 5, 60)}}}
vr = m.table(numbers)
check('<span>standing</span>' in vr and '<td>70</td><td class="with">90</td>' in vr and '21.5 %' in vr, 'a row: the stretch, without and with')
check('Market' not in vr, 'a place with one side only is left out')
check('Frames a second' in vr and 'late beats' in vr and '<th>without</th><th>with</th>' in vr, 'the VR table: English headers')
flat = m.table(numbers, flat=True)
check('slowest 1 %' in flat and '<td>50</td><td class="with">80</td>' in flat, "the flat table: the 1 % low instead of late beats")

GERMAN = re.compile(r'[äöüÄÖÜß„“]|\b(ohne|mit|und|der|die|das|noch|nicht|Bilder|Zahlen|Seite|Läufe|Stand|Filme?|Diagramm|Kurzbeschreibung)\b')
for name in ('review-page.py', 'plugins-review-page.py', 'plugin-charts.py'):
    text = open(os.path.join(HERE, name)).read()
    literals = re.findall(r"'''.*?'''|'[^'\n]*'|\"[^\"\n]*\"", text, flags=re.S)
    found = sorted({hit.group(0) for lit in literals for hit in GERMAN.finditer(lit)})
    check(not found, f'{name}: German in the page text: {found}')

print('review-page-test:', 'FAIL' if failures else 'ok', f'({failures} failures)' if failures else '')
raise SystemExit(1 if failures else 0)
