#!/usr/bin/env python3
"""Install the private, opt-in vegetation alpha scheduling experiment."""
import argparse

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
import fog_adapter
import replay_checks
import coverage_adapter
import wave_adapter
import opaque_adapter
from merge_xr import ROOT


def small(text, old):
    if old.count('\n') <= 1000:
        return text
    n = text.count('\n')-old.count('\n')+1
    text = text.replace('\n\n', '\n', max(n, 0))
    require(text.count('\n') < old.count('\n'), 'oversize renderer adapter')
    return text


def header(text):
    site = '    VkShaderModule module = VK_NULL_HANDLE;'
    text = replace(text, site, site+'\n    VkShaderModule benchOriginal = VK_NULL_HANDLE;')
    site = '    VkDevice m_hDevice = VK_NULL_HANDLE;'
    text = replace(text, site, site+'\n    bool m_bBenchDemote = false;')
    return '#include "VegetationFlags.h"\n'+text


def device(text):
    head = 'bool VulkanDevice::Init('
    pos = text.index(head)
    end = text.index('\n}', pos)
    site = '    openxr::AddDeviceExtensions(kDevExt, kExt);'
    body = replace(text[pos:end], site, site+'''
    VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT demote{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES_EXT};
    m_bBenchDemote = enableDemote(m_hPhysical, e12, kDevExt, kExt, demote);''')
    return text[:pos]+'#include "VegetationDevice.inc"\n'+body.replace('\n\n', '\n', 3)+text[end:]


def draw(text):
    first = 'bool VulkanDevice::PrepareDraw('
    text = replace(text, first, '#include "VegetationBind.inc"\n'+first)
    pos = text.index(first)
    end = text.index('\n}', pos)
    body = replace(text[pos:end], 'k.ps = db.ps->module;', 'k.ps = selectVegetation(*db.ps);')
    text = text[:pos]+body.replace('\n\n', '\n', 1)+text[end:]
    return replace(text, 'm_bProfGpu && fragment::measure', 'm_bProfGpu && ::vegetation::probe() && fragment::measure')


def resources(text):
    text = '#include "VegetationLogic.h"\n'+text
    first = 'void VulkanDevice::BuildShader('
    text = replace(text, first, '#include "VegetationCompile.inc"\n'+first)
    text = replace(text, 'CompileModule(kGlsl, m.pixel, acName, m, bCount)',
                   'buildVegetation(*this, m, kGlsl, acName, bCount)')
    site = '    VkShaderModule h = m.module;'
    return replace(text, site, '    releaseOriginal(d, m.benchOriginal);\n'+site)


def profile(text):
    for call in ('open', 'reset', 'done'):
        prefix = 'if (m_bProfGpu) ' if call == 'open' else ''
        site = '    '+prefix+'fragment::queries.'+call+'('
        text = replace(text, site, '    if (m_bProfGpu && ::vegetation::probe()) fragment::queries.'+call+'(')
    return text


def dispatch(text):
    text = replace(text, 'd.m_bProfGpu && replayDepth', 'd.m_bProfGpu && ::vegetation::probe() && replayDepth')
    return replace(text, 'if (::benchalpha::proof() && compareAlpha',
                   'if ((::benchalpha::proof() || ::vegetation::proof()) && compareAlpha')


def proof(text):
    text = replace(text, '!::benchalpha::enabled()', '(!::benchalpha::enabled() && !::vegetation::proof())')
    site = '    if (paintedAlpha[grass] >= 2'
    text = replace(text, site, '    if (paintedAlpha[grass] >= (::vegetation::proof() ? 3u : 2u)')
    site = '    Snapshot colour, depth;'
    return replace(text, site, '''    if (::vegetation::proof()) {
        auto* ps = static_cast<VkPixelShaderObj*>(d.m_kApi.ps);
        if (!ps || ps->m_kModule.state.load(std::memory_order_acquire) != ShaderModule::kReady ||
            (!ps->m_kModule.benchOriginal && !ps->m_kModule.benchWave)) {
            fprintf(stderr, "EarlySkipped tag=%u bytes=%zu\\n", tag, ps ? ps->m_kCode.size()*4 : size_t{});
            return false;
        }
        fprintf(stderr, "EarlySample tag=%u bytes=%zu blend=%u\\n", tag, ps->m_kCode.size()*4,
                unsigned(d.m_kApi.rs[D3DRS_ALPHABLENDENABLE]));
    }
    Snapshot colour, depth;''')


def select_blended(body):
    site = '    const bool grass = tag == 406;'
    return replace(body, site, site+'''
    if (::vegetation::proof() && grass && !a.rs[D3DRS_ALPHABLENDENABLE]) return false;''')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--post-trace',action='store_true',help='time post draws')
    parser.add_argument('--fold-clear',action='store_true',help='merge a pending clear on a disjoint transition')
    parser.add_argument('--mirror-proof',action='store_true',help='compare the mirror against a copy')
    parser.add_argument('--gradients',action='store_true',help='add explicit gradient replays')
    parser.add_argument('--opaque',action='store_true',help='enable optional blend proof')
    parser.add_argument('--tiles', action='store_true', help='enable the optional grass locality trial')
    parser.add_argument('--repeat-proof', action='store_true', help='repeat the original and the candidate on the same input')
    samples = parser.add_mutually_exclusive_group()
    samples.add_argument('--mixed-proof', action='store_true', help='alternate blended and opaque grass in the replay')
    samples.add_argument('--blended-proof', action='store_true', help='sample only blended grass in the replay')
    args = parser.parse_args()
    vk = ROOT/'fork/src/RHI/Vulkan'
    require(vk.resolve() == vk and (vk/'FragmentProbe.h').is_file(), 'private counter tree required')
    hooks = {'VkDevice.h': header, 'VkDevice.cpp': device, 'VkDraw.cpp': draw, 'VkResources.cpp': resources,
             'VkProfile.cpp': profile, 'GeometryFront.inc': dispatch,
             'GeometryConfig.inc': lambda body: body+'#include "VegetationConfig.inc"\n'}
    sources = ('VegetationFlags.h', 'VegetationLogic.h', 'VegetationMask.h', 'VegetationBind.inc',
               'VegetationCompile.inc', 'VegetationDevice.inc', 'VegetationConfig.inc')
    files = {name: (HERE/name).read_text() for name in sources}
    files['AlphaProof.inc'] = proof((HERE/'AlphaProof.inc').read_text())
    if args.blended_proof:
        files['AlphaProof.inc'] = select_blended(files['AlphaProof.inc'])
    elif args.mixed_proof:
        files['AlphaProof.inc'] = fog_adapter.sample_both(files['AlphaProof.inc'])
    if args.repeat_proof:
        files['AlphaProof.inc'] = replay_checks.install(files['AlphaProof.inc'])
        files['AlphaStability.inc'] = (HERE/'AlphaStability.inc').read_text()
    if not (vk/'VegetationFlags.h').exists():
        for name, transform in hooks.items():
            body = (vk/name).read_text()
            files[name] = small(transform(body), body)
    else:
        for name in hooks:
            require('vegetation' in (vk/name).read_text().lower() or name == 'VkDevice.h', 'stale '+name)
    for name in ('GrassPlacement.h','FogLogic.h','ShaderPairLogic.h','ShaderPairs.inc','QuadLogic.h','QuadDevice.inc'):
        files[name] = (HERE/name).read_text()
    files['SceneTrace.inc'] = (HERE/'SceneTrace.inc').read_text() + '\nunsigned ActivePairPass() { return sceneTrace.active; }\n'
    files['VegetationFlags.h'] += '#include "VegetationMask.h"\n'
    fog_adapter.install(files, vk)
    coverage_adapter.install(files, vk)
    wave_adapter.install(files, vk)
    if args.tiles:
        import tile_overlay
        tile_overlay.install(files)
    opaque_adapter.install(files,vk,args.opaque)
    if args.gradients:
        import gradient_adapter
        gradient_adapter.install(files)
    import post_adapter
    post_adapter.install(files,vk,args.post_trace)
    import clear_adapter
    clear_adapter.install(files,args.fold_clear)
    import mirror_adapter
    stereo=mirror_adapter.install(files,vk,args.mirror_proof)
    for name in files:
        require((vk/name).resolve() == vk/name, 'unexpected destination link')
    for name, body in files.items():
        dest = vk/name
        if not dest.exists() or dest.read_text() != body:
            dest.write_text(body)
    if stereo:
        stereo[0].write_text(stereo[1])


if __name__ == '__main__':
    main()
