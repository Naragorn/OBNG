"""Read the final cumulative summary. An adapter probe can print one early."""

import re
from bench_frames import require


def validation(text):
    totals = list(re.finditer(r'^total: (\d+) errors, (\d+) warnings$', text, re.M))
    require(totals, 'no Vulkan validation summary')
    last = totals[-1]
    require(not text[last.end():].strip(), 'validation messages after summary')
    errors, warnings = map(int, last.groups())
    require(not errors and '[E]' not in text, 'Vulkan validation error')
    require(warnings >= text.count('[W]'), 'validation summary lost messages')
    return warnings
