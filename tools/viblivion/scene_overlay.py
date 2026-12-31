#!/usr/bin/env python3
"""Add diagnostic scene timestamps to the private Vulkan geometry build."""

import re
import shutil

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT


def profile(text):
    text = replace(text, 'void VulkanDevice::ProfInit()', '#include "SceneTrace.inc"\n\nvoid VulkanDevice::ProfInit()')
    slot = '    if (s.used >= kProfQueries)'
    text = replace(text, slot, '    sceneTrace.mark(m_uiFrame, s.used);\n'+slot)
    mark = '        r.gpuTotal += ms;'
    text = replace(text, mark, mark+'\n        if (s.category[i] == 2) sceneTrace.record(uiSlot, i, s.frame, ms);')
    mark = '    m_dTimestampPeriod = m_kProps.limits.timestampPeriod;'
    return replace(text, mark, mark+'\n    if (m_bProfGpu) sceneTrace.open();')


def front(text):
    site = '#include "RHI/Vulkan/VkDevice.h"'
    text = replace(text, site, site+'\n#include "SceneScope.h"')
    site = '#include "GeometryFront.inc"'
    text = replace(text, site, site+'\n#include "SceneFront.inc"')
    site = 'void VulkanDevice::ApiMarkDrawBuffers()\n{'
    text = replace(text, site, site+'\n    SceneDraw(*this, ::scenetrace::current());')
    # User-memory geometry and a new top-level event start unattributed.
    for marker in ('void VulkanDevice::BeginEvent(', 'HRESULT VulkanDevice::DrawPrimitiveUP(',
                   'HRESULT VulkanDevice::DrawIndexedPrimitiveUP('):
        start = text.index('\n{\n', text.index(marker))+3
        text = text[:start]+'    SceneDraw(*this, 0);\n'+text[start:]
    return text


def compact(text, function):
    # Both original functions exceed the size budget. Keep their wrappers
    # smaller by putting two existing opening braces on the control line.
    start = text.index(function)
    end = text.index('\n}', start)
    body, count = re.subn(r'(?m)^( +(?:if|while) \(.*\))\n +\{\n', r'\1 {\n', text[start:end], count=2)
    require(count == 2, 'unexpected pass body')
    return text[:start]+body+text[end:]


def accumulator(text):
    site = '    if (!(akPassLists[usIndex].Allocator.m_uiCount > 0))\n        return;'
    text = replace(text, site, '    if (!akPassLists[usIndex].Allocator.m_uiCount) return;\n'
                   '    ::scenetrace::Scope benchPass(aiPassEnum);')
    site = '    UInt16 usPass = ausPass;'
    text = replace(text, site, '    ::scenetrace::Scope benchPass(ausPass);\n'+site)
    return compact(text, 'void BSShaderAccumulator::RenderPassList(')


def distant(text):
    start = text.index('void BSBatchRenderer::RenderDistantLODPassList(')
    site = text.index('\n{\n', start)+3
    text = text[:site]+'    ::scenetrace::Scope benchPass(ausPass);\n'+text[site:]
    return compact(text, 'void BSBatchRenderer::RenderDistantLODPassList(')


def shaders(text, apply):
    result = '#include "RHI/Vulkan/SceneScope.h"\n'+apply(text)
    result = result.replace('\n\n', '\n', 1)
    require(result.count('\n') < text.count('\n'), 'oversize shader adapter')
    return result


def main():
    src = ROOT/'fork/src'
    vk = src/'RHI/Vulkan'
    require(src.resolve() == src and (vk/'GeometryFront.inc').is_file(), 'private geometry tree required')
    hooks = {vk/'VkFront.cpp': front, vk/'VkProfile.cpp': profile,
             src/'BSShader/BSShaderAccumulator.cpp': lambda text: shaders(text, accumulator),
             src/'BSShader/ParallaxShader.cpp': lambda text: shaders(text, distant)}
    if not (vk/'SceneScope.h').exists():
        changes = {}
        for file, apply in hooks.items():
            require(file.resolve() == file, 'unexpected source link')
            changes[file] = apply(file.read_text())
        for file, body in changes.items():
            file.write_text(body)
    for name in ('SceneTrace.inc', 'SceneFront.inc', 'SceneScope.h'):
        target = vk/name
        require(target.resolve() == target, 'unexpected destination link')
        if not target.exists() or target.read_bytes() != (HERE/name).read_bytes():
            shutil.copyfile(HERE/name, target)


if __name__ == '__main__':
    main()
