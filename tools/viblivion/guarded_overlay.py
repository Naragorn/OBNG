#!/usr/bin/env python3
"""Harden a private harness binary. Apply once to the reviewed merge."""

import re
import shutil

from bench_frames import require
from bench_plan import HERE
from merge_xr import ROOT


def replace(text, old, new, count=1):
    require(text.count(old) == count, 'unexpected patch site: '+old)
    return text.replace(old, new)


def errors(text):
    text = replace(text, '#include <stdlib.h>', '#include <stdlib.h>\n#include "VkHarnessGuard.h"')
    text = replace(text, '    static int s_iCount;\n    if (s_iCount++ < 50)',
                   '    if (::paired::report(eResult, pExpr, pFile, iLine))')
    # The first adapter's destruction writes a premature summary. Count any
    # later messages even when the per-message detail limit has been reached.
    text = replace(text, '    static bool s_bWritten;\n    if (s_bWritten)\n        return;\n    s_bWritten = true;',
                   '    if (!::paired::needsSummary())\n        return;')
    return replace(text, '    if (s_pValidationLog && c.first++ < 3)',
                   '    ::paired::dirty = true;\n    if (c.first++ < 3 && s_pValidationLog)')


def device(text):
    text = replace(text, '#include <algorithm>', '#include <algorithm>\n#include "VkHarnessGuard.h"')
    for name, count in (('vkDeviceWaitIdle', 4), ('vkGetSemaphoreCounterValue', 2), ('vkGetFenceStatus', 1)):
        pattern = r'\b'+name+r'\([^()\n]*\)'
        text, changes = re.subn(pattern, lambda m: f'::paired::checked({m[0]}, "{name}", __FILE__, __LINE__)', text)
        require(changes == count, 'unexpected '+name+' sites')
    # Both filter paths use nearest at identical dimensions. Do not ask the
    # driver for linear-filter capabilities when there is no scaling.
    return replace(text, '    VkFormatProperties kBackProps;\n'
                   '    vkGetPhysicalDeviceFormatProperties(m_hPhysical, kBack.format, &kBackProps);\n'
                   '    bool bLinear = !bSame && (kBackProps.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);',
                   '    const bool bLinear = ::paired::linear(m_hPhysical, kBack.format, bSame);')


def main():
    directory = ROOT/'fork/src/RHI/Vulkan'
    require(directory.resolve() == directory, 'private source required')
    instance = directory/'VkInstance.cpp'
    target = directory/'VkDevice.cpp'
    updates = {instance: errors(instance.read_text()), target: device(target.read_text())}
    shutil.copyfile(HERE/'VkHarnessGuard.h', directory/'VkHarnessGuard.h')
    for path, data in updates.items():
        path.write_text(data)


if __name__ == '__main__':
    main()
