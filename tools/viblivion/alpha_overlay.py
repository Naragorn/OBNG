#!/usr/bin/env python3
"""Specialize the existing Vulkan alpha test key in the private scene build."""

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT


def draw(text):
    text = replace(text, '#include <algorithm>', '#include <algorithm>\n#include "AlphaMode.h"')
    site = 'm_adwRS[D3DRS_ALPHATESTENABLE] && m_adwRS[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS'
    new = '::benchalpha::key(m_adwRS[D3DRS_ALPHATESTENABLE], m_adwRS[D3DRS_ALPHAFUNC])'
    text = replace(text, site, new).replace('\n\n', '\n', 2)
    start = text.index('bool VulkanDevice::PrepareDraw(')
    end = text.index('\n}', start)
    return text[:start]+text[start:end].replace('\n\n', '\n', 2)+text[end:]


def shader(text):
    # Old keys (0 or 1) still mean disabled or a uniform-selected function.
    # No change to round, clamp, reference, coordinates or kill placement.
    return replace(text, 'int func = rs.miscI.x;',
                   'int func = d3d_alpha_on == 1 ? rs.miscI.x : d3d_alpha_on;')


def front(text):
    site = '#include "SceneScope.h"'
    return replace(text, site, site+'\n#include "AlphaMode.h"')


def dispatch(text):
    site = '#include "GeometryProof.inc"'
    text = replace(text, site, site+'\n#include "AlphaProof.inc"')
    site = '    auto result = filter('
    return replace(text, site, '    if (::benchalpha::proof() && compareAlpha(d, type, base, minimum, '
                   'vertices, start, count)) return;\n'+site)


def main():
    vk = ROOT/'fork/src/RHI/Vulkan'
    require(vk.resolve() == vk and (vk/'SceneScope.h').is_file(), 'private scene build required')
    hooks = {'VkDraw.cpp': draw, 'VkShaderInterface.h': shader, 'VkFront.cpp': front}
    files = {f: (HERE/f).read_text() for f in ('AlphaMode.h', 'AlphaProof.inc', 'AlphaConfig.inc')}
    files['GeometryFront.inc'] = dispatch((HERE/'GeometryFront.inc').read_text())
    files['GeometryConfig.inc'] = (HERE/'GeometryConfig.inc').read_text()+'#include "AlphaConfig.inc"\n'
    if not (vk/'AlphaMode.h').exists():
        for name, hook in hooks.items():
            body = (vk/name).read_text()
            files[name] = hook(body)
            if body.count('\n') > 1000:
                require(files[name].count('\n') < body.count('\n'), 'oversize adapter')
    else:
        for name, marker in zip(hooks, ('::benchalpha::key(', 'd3d_alpha_on == 1 ?', '"AlphaMode.h"')):
            require((vk/name).read_text().count(marker) == 1, 'incomplete alpha overlay')
    for name in files:
        require((vk/name).resolve() == vk/name, 'unexpected destination link')
    for name, body in files.items():
        dest = vk/name
        if not dest.exists() or dest.read_text() != body:
            dest.write_text(body)


if __name__ == '__main__':
    main()
