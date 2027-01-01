"""Upgrade either a fresh or an existing private vegetation build for fog specialization."""
from bench_frames import require
from guarded_overlay import replace


def install(files, vk):
    sites = {
        'VkDevice.h': [('bool pixel = false;', 'bool pixel = false, benchFog = false;'),
                       ('bool m_bBenchDemote = false;', 'bool m_bBenchDemote = false, m_bBenchQuad = false;'),
                       ('m_bBenchQuad = false;', 'm_bBenchQuad = false; bool m_bBenchDual = false;')],
        'VkDevice.cpp': [('    openxr::AddDeviceExtensions(kDevExt, kExt);\n'
                          '    VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT demote{'
                          'VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES_EXT};\n'
                          '    m_bBenchDemote = enableDemote(m_hPhysical, e12, kDevExt, kExt, demote);',
                          '    VegetationFeatures features;\n'
                          '    enableVegetation(*this, e12, kDevExt, kExt, features);')],
        'VkResources.cpp': [('#include "VegetationLogic.h"', '#include "FogLogic.h"'),
                            ('#include "FogLogic.h"', '#include "FogLogic.h"\n#include "QuadLogic.h"')],
        'VkDraw.cpp': [('#include "AlphaMode.h"', '#include "AlphaMode.h"\n#include "FogLogic.h"\n#include "ShaderPairLogic.h"\n#include <cstdio>'),
                       ('    k.ps = selectVegetation(*db.ps);\n'
                        '    k.alphaTest = ::benchalpha::key(m_adwRS[D3DRS_ALPHATESTENABLE], m_adwRS[D3DRS_ALPHAFUNC]);',
                        '    setVegetation(k, *db.ps, m_adwRS, m_uiPresents+1, m_bProfGpu);'),
                       ('    m_kProf.verts += uiVertexCount;\n'
                        '    if (m_bProfGpu && ::vegetation::probe() && fragment::measure(*this, bIndexed, uiVertexCount, uiFirst, iBaseVertex)) return;',
                        '    if (recordDraw(*this, *s_kDraw.ps, k, bIndexed, uiVertexCount, uiFirst, iBaseVertex)) return;')]
    }
    for name, changes in sites.items():
        before = files[name] if name in files else (vk/name).read_text()
        body = before
        for old, new in changes:
            if new in body:
                require(body.count(new) == 1, 'repeated fog hook')
            else:
                body = replace(body, old, new)
        if body != before and before.count('\n') > 1000:
            needed = 1 + body.count('\n') - before.count('\n')
            body = body.replace('\n\n', '\n', max(0, needed))
            require(body.count('\n') < before.count('\n'), 'oversize adapter')
        files[name] = body


def sample_both(body):
    site = '    const bool grass = tag == 406;'
    body = replace(body, site, site+'''
    if (::vegetation::proof() && grass &&
        (bool(a.rs[D3DRS_ALPHABLENDENABLE]) != (paintedAlpha[1] != 1))) return false;''')
    # A fixed stride can repeatedly hit the same draw after the frame gap.
    old = '    if (trials[grass] >= 7 || ++seen[grass] % 37 != 3) return false;'
    return replace(body, old, '''    if (::vegetation::proof()) {
        constexpr unsigned picks[] = {3, 17, 7, 29, 11, 37, 5, 23, 41, 13, 31, 2, 19, 43, 47, 53};
        if (trials[grass] >= sizeof(picks)/sizeof(*picks)) return false;
        if (++seen[grass] < picks[trials[grass]]) return false;
        seen[grass] = 0;
    } else if (trials[grass] >= 7 || ++seen[grass] % 37 != 3) return false;''')
