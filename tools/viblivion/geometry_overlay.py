#!/usr/bin/env python3
"""Opt-in geometry trials for the reviewed, private render-thread merge."""

import shutil

from bench_frames import require
from bench_plan import HERE, PROJECT
from guarded_overlay import replace
from merge_xr import ROOT

ADAPTERS = ('GeometryBuffers.h', 'GeometryTag.h', 'GeometryDraw.inc', 'GeometryFront.inc',
            'GeometryProof.inc', 'GeometryConfig.inc')
KERNELS = ('GrassTrimLogic.h', 'TerrainLayerLogic.h')


def device(text):
    text = replace(text, '#include <deque>', '#include <deque>\n#include "GeometryBuffers.h"')
    text = replace(text, '    bool m_bWritten = false,', '    ::benchgeo::Buffer bench;\n    bool m_bWritten = false,')
    return replace(text, '    bool pixel = false;', '''    ::benchgeo::Shader bench{};
    uint8_t layers{};
    bool pixel = false;''')


def resources(text):
    # Both immutable code and the authoritative bytes before upload are API-side.
    text = replace(text, '#include <algorithm>', '#include <algorithm>\n#include "GeometryTag.h"')
    site = '        const uint8_t* pSrc = m_pShadow + m_uiLockOffset;'
    text = replace(text, site, site+'''
        bench.upload(m_eVkUsage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT, pSrc, m_uiLength,
                     !m_uiLockOffset && m_uiLockSize == m_uiLength, ::benchgeo::useLand(), ::benchgeo::useGrass());''')
    site = '    p->m_kModule.pixel = bPixel;'
    return replace(text, site, site+'''
    const auto tag = ::benchgeo::pending();
    p->m_kModule.layers = bPixel && tag.code == pFunction ? uint8_t(tag.mask) : 0;
    p->m_kModule.bench = p->m_kModule.layers ? ::benchgeo::Shader::FusedPS :
        ::benchgeo::program(bPixel, pFunction, n*sizeof(DWORD));''')


def shaders(text):
    site = '#include "BSShader/LandFuseShader.h"'
    text = replace(text, site, site+'\n#include "RHI/Vulkan/GeometryTag.h"')
    start = text.index('rhi::PixelShader* LandFuseShaderFor(')
    end = text.index('bool LandFuseUsable()', start)
    # Never tag point lights, the separate additive alpha draw or a mod shader.
    body = replace(text[start:end], 'apDevice->CreatePixelShader((const DWORD*)kCode.data(), &pShader)',
                   '::benchgeo::create(apDevice, (const DWORD*)kCode.data(), &pShader, auiLayers, abAlpha)')
    return text[:start]+body+text[end:]


def front(text):
    site = 'void VulkanDevice::ApiMarkDrawBuffers()'
    text = replace(text, site, '#include "GeometryFront.inc"\n\n'+site)
    args = 'PrimitiveType, BaseVertexIndex, MinVertexIndex, NumVertices, startIndex, primCount'
    return replace(text, 'Emit([=]() { W_DrawIndexedPrimitive('+args+'); });', 'geometry::dispatch(*this, '+args+');')


def draw(text):
    site = 'static VkIndexType s_eIBType;'
    return replace(text, site, site+'\n#include "GeometryDraw.inc"')


def changes(src):
    vk = src/'RHI/Vulkan'
    hooks = {vk/'VkFront.cpp': front, vk/'VkResources.cpp': resources, vk/'VkDevice.h': device,
             vk/'VkDraw.cpp': draw, src/'BSShader/ParallaxShader.cpp': shaders,
             src/'RHI/RHIConfig.cpp': lambda text: text+'\n#include "Vulkan/GeometryConfig.inc"\n'}
    output = {}
    for path, transform in hooks.items():
        require(path.resolve() == path, 'unexpected source symlink')
        old = path.read_text()
        new = transform(old)
        if old.count('\n') >= 1000:
            # Keep oversized upstream files smaller, without removing any code.
            n = new.count('\n') - old.count('\n') + 1
            new = new.replace('\n\n', '\n', n)
            require(new.count('\n') < old.count('\n'), 'oversize adapter')
        output[path] = new
    return output


def main():
    src = ROOT/'fork/src'
    require(src.resolve() == src and (ROOT/'Oblivion.guarded').is_file(), 'expected private stereo build')
    vk = src/'RHI/Vulkan'
    marker = vk/'GeometryBuffers.h'
    require(not marker.is_symlink(), 'unexpected marker symlink')
    if not marker.exists():
        output = changes(src)
        for path, text in output.items():
            path.write_text(text)
    for name in KERNELS + ADAPTERS:
        path = (PROJECT/'src/engine/render' if name in KERNELS else HERE)/name
        target = vk/name
        require(target.resolve() == target, 'unexpected destination symlink')
        if not target.is_file() or path.read_bytes() != target.read_bytes():
            shutil.copyfile(path, target)


if __name__ == '__main__':
    main()
