#!/usr/bin/env python3
"""Private hardware counter build. Never time a counter replay."""

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT


def include(text):
    site = '#include "RHI/Vulkan/VkDevice.h"'
    return replace(text, site, site+'\n#include "FragmentProbe.h"')


def profile(text):
    for site, code in (
        ('#include "SceneTrace.inc"', '#include "FragmentStats.inc"'),
        ('    if (m_bProfGpu) sceneTrace.open();', '    if (m_bProfGpu) fragment::queries.open(m_hDevice);'),
        ('void VulkanDevice::ProfShutdown()\n{', '    fragment::queries.shutdown(m_hDevice);'),
        ('    vkCmdResetQueryPool(hCmd, s.pool, 0, kProfQueries);',
         '    fragment::queries.reset(m_uiFrame, hCmd);'),
        ('    uint64_t auiTimes[kProfQueries];', '    fragment::queries.done(m_hDevice, uiSlot, s.frame);')):
        text = replace(text, site, site+'\n'+code)
    return include(text)


def device(text):
    pos = text.index('bool VulkanDevice::Init(')
    end = text.index('\n}', pos)
    site = '    f.independentBlend = a.independentBlend;'
    body = replace(text[pos:end], site, site+'\n    f.pipelineStatisticsQuery = a.pipelineStatisticsQuery;')
    return text[:pos]+body.replace('\n\n', '\n', 2)+text[end:]


def draw(text):
    pos = text.index('    m_kProf.verts += uiVertexCount;')
    end = text.index('\n}', pos)
    old = text[pos:end]
    require(old.count('vkCmdDraw') == 2, 'unexpected draw site')
    body = old.splitlines()[0]+'''
    if (m_bProfGpu && fragment::measure(*this, bIndexed, uiVertexCount, uiFirst, iBaseVertex)) return;
    if (bIndexed) vkCmdDrawIndexed(hCmd, uiVertexCount, 1, uiFirst, iBaseVertex, 0);
    else vkCmdDraw(hCmd, uiVertexCount, 1, uiFirst, 0);'''
    return include(text[:pos]+body+text[end:]).replace('\n\n', '\n', 1)


def dispatch(text):
    site = '#include "AlphaProof.inc"'
    text = replace(text, site, site+'\n#include "FragmentFront.inc"')
    site = '    if (::benchalpha::proof()'
    return replace(text, site, '    if (d.m_bProfGpu && replayDepth(d, type, base, minimum, vertices, start, count)) '
                   'return;\n'+site)


def main():
    vk = ROOT/'fork/src/RHI/Vulkan'
    require(vk.resolve() == vk and (vk/'AlphaMode.h').is_file(), 'private alpha tree required')
    hooks = {'VkDevice.cpp': device, 'VkDraw.cpp': draw, 'VkProfile.cpp': profile,
             'VkFront.cpp': include, 'GeometryFront.inc': dispatch}
    changes = {name: (HERE/name).read_text() for name in
               ('FragmentProbe.h', 'FragmentStats.inc', 'FragmentFront.inc')}
    if not (vk/'FragmentProbe.h').exists():
        for name, transform in hooks.items():
            body = (vk/name).read_text()
            changes[name] = transform(body)
            if body.count('\n') > 1000:
                require(changes[name].count('\n') < body.count('\n'), 'oversize '+name)
    else:
        for name, flag in zip(hooks, ('f.pipelineStatisticsQuery', 'fragment::measure', 'fragment::queries.open',
                                     'FragmentProbe.h', 'replayDepth(')):
            require((vk/name).read_text().count(flag) == 1, 'incomplete counter overlay')
    for name in changes:
        require((vk/name).resolve() == vk/name, 'unexpected destination link')
    for name, body in changes.items():
        dest = vk/name
        if not dest.exists() or dest.read_text() != body:
            dest.write_text(body)


if __name__ == '__main__':
    main()
