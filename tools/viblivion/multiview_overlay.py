"""Apply the native XR multiview adapter only to the reviewed private build."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import depth_seed_overlay as seed
import depth_counts_overlay as counters

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT

VK = ROOT/'fork/src/RHI/Vulkan'
BASE = ROOT/'mv_base'
FILES = ('MvConfig.inc MvDevice.inc MvRecord.inc MvPair.inc MvReplay.inc MvProof.inc EyeCost.inc '
         'GrassDepth.h GrassDepthDraw.inc GrassDepthProof.inc '
         'MvPlan.h MultiviewShader.h MvCapture.h MvHooks.h MvEye.h MvUniform.h MvUpload.inc').split()
SOURCES = {'../RHIConfig.cpp':'71d8cdbe1acad','../../VR/Stereo.cpp':'f1151023108c3',
           'VkDevice.cpp':'e46147d290a67','VkDevice.h':'98aead03f61c0',
           'VkDraw.cpp':'22f7535a3c1dd','VkFront.cpp':'d9d41a479c3ba',
           'VkPipelines.cpp':'9b818e06fda72','VkProfile.cpp':'62098d2d19ef7',
           'VkResources.cpp':'26c9ae08c97fb','VkOpenXR.cpp':'85106b230e36c',**seed.SOURCES,**counters.SOURCES}


def include(text, name):
    head = '#include "RHI/Vulkan/VkDevice.h"'
    return replace(text,head,head+f'\n#include "{name}"')


def header(source):
    source = replace(source,'class VulkanDevice;', 'class VulkanDevice;\nnamespace mv { struct Context; }')
    source = replace(source,'    VulkanDevice(VulkanInstance* pInstance);',
                     '    mv::Context* mvContext = nullptr;\n    VkDescriptorSet mvBoundSet{};\n'
                     '    void FlushRetired();\n    void QueueRetired(FrameSlot& f);\n    void AdvanceTrace();\n'
                     '    VulkanDevice(VulkanInstance* pInstance);')
    source = replace(source,'    VkShaderModule benchOriginal = VK_NULL_HANDLE;',
                     '    VkShaderModule benchOriginal = VK_NULL_HANDLE, mvModule{}, mvNoClip{}, seed{};\n'
                     '    uint64_t mvInputs = UINT64_MAX;')
    return replace(source,'struct GpuImage\n{',
                   'struct GpuImage\n{\n    VkImageView mvArray{}, mvLeft{}, mvSample{};')


def end_query(source):
    site = 'vkCmdEndQuery(Frame().main, m_hOcclusionPool, q->m_kSlots.back());'
    return replace(source,site,'if (!mv::query(*this,m_hOcclusionPool,q->m_kSlots.back(),false)) '+site)


def factor(source, owner, first, after, signature, call, *, discard_guards=False):
    """Move a complete block into a helper within the private translation unit."""
    location = source.index(owner)
    start = source.index(first,location)
    end = source.index(after,start)
    body = source[start:end]
    require(0<body.count('\n')<96 and body.count('{')==body.count('}'),'unexpected block: '+first)
    if discard_guards:
        body = body.replace('if (!mvContext || !mv::recording(*this)) ','')
    return (source[:location]+signature+'\n{\n'+body+'}\n\n'+source[location:start]+call+'\n'+source[end:])


def device_blocks(source):
    source = factor(source,'ULONG VulkanDevice::Release()', '        for (FrameSlot& f : m_akFrames)\n'
                    '        {\n            for (auto& fn : f.deferred)', '        DestroyDrawResources();',
                    'void VulkanDevice::FlushRetired()', '        FlushRetired();')
    source = factor(source,'void VulkanDevice::Submit(', '    {\n        // Resources released on other threads:',
                    '    f.apiFrame =', 'void VulkanDevice::QueueRetired(FrameSlot& f)', '    QueueRetired(f);')
    return factor(source,'HRESULT VulkanDevice::W_Present(', '    if (m_bTracing)\n',
                  '    EndRendering();','void VulkanDevice::AdvanceTrace()', '    AdvanceTrace();')


def device(source):
    source = include(source,'MvDevice.inc')
    source = device_blocks(source)
    source = replace(source,'    VkPhysicalDeviceFeatures2 eF2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};\n'
                     '    eF2.pNext = &e12;', '    mv::Features eF2(*this,e12);')
    source = replace(source,'    ProfInit();','    eF2.initialize(*this);')
    source = replace(source,'    DestroyDrawResources();','    mv::stop(*this);\n        DestroyDrawResources();')
    live = '                vmaDestroyImage(m_hAllocator, s->img.image, s->img.alloc);'
    source = replace(source,live,'                mv::releaseViews(*this,s->img);\n'+live)
    source = replace(source,'    vkCmdBeginRendering(hCmd, &kInfo);',
                     '    if (!mv::begin(*this,kInfo)) vkCmdBeginRendering(hCmd, &kInfo);')
    source = replace(source,'        vkCmdEndRendering(Frame().main);',
                     '        if (!mv::end(*this)) vkCmdEndRendering(Frame().main);')
    source = replace(source,'    vkCmdPipelineBarrier2(hCmd, &d);\n    kImg.layout',
                     '    if (hCmd != Frame().main || !mv::barrier(*this,kImg,b)) vkCmdPipelineBarrier2(hCmd, &d);\n    kImg.layout')
    source = replace(source,'        EndRendering();\n        return MainCmd();',
                     '        EndRendering();\n        mv::cancel(*this);\n        return MainCmd();')
    for start in ('    vkCmdClearAttachments(Frame().main,', '    AdvanceTrace();',
                  '    EndRendering();\n    FrameSlot& f = Frame();'):
        source = replace(source,start,'    mv::cancel(*this);\n'+start)
    return end_query(source)


def resources(source):
    source = include(source,'MvHooks.h')
    source = replace(source,'    releaseOriginal(d, m.benchOriginal);',
                     '    releaseOriginal(d, m.seed);\n    releaseOriginal(d, m.benchOriginal);')
    source = replace(source,'    kInfo.arrayLayers = s.faces;', '''    bool stereoImage = mv::layered(*this,img);
    kInfo.arrayLayers = stereoImage ? 2 : s.faces;''')
    source = replace(source,'    if (r == VK_SUCCESS && m_bPageable',
                     '''    if (stereoImage && r != VK_SUCCESS) {
        stereoImage = false;
        kInfo.arrayLayers = s.faces;
        r = vmaCreateImage(m_hAllocator,&kInfo,&kAlloc,&img.image,&img.alloc,&kAllocInfo);
    }
    if (r == VK_SUCCESS && m_bPageable''')
    source = replace(source,'    s.hasImage = true;\n    return true;\n}\nVkImageView',
                     '    if (stereoImage) mv::views(*this,img,f);\n    s.hasImage = true;\n    return true;\n}\nVkImageView')
    source = replace(source,'    VkImageView hView = kImg.sampledView;',
                     '    VkImageView hView = kImg.sampledView, extra[] = {kImg.mvArray,kImg.mvLeft,kImg.mvSample};')
    source = replace(source,'        vmaDestroyImage(hAllocator, hImage, hAlloc);',
                     '''        for (auto v : extra) if (v) vkDestroyImageView(hDevice,v,0);
        vmaDestroyImage(hAllocator, hImage, hAlloc);''')
    source = replace(source,'    if (bPixel)\n    {\n        kOut.psInMask',
                     '    mv::shaders(*this,kOut,kInfo,glsl,kNoClip,bPixel);\n'
                     '    if (bPixel)\n    {\n        kOut.psInMask')
    source = replace(source,'    VkCommandBuffer hCmd = MainCmd();',
                     '    mv::cancel(*this);\n    VkCommandBuffer hCmd = MainCmd();',5)
    source = replace(source,'    mv::cancel(*this);\n    VkCommandBuffer hCmd = MainCmd();\n    si.lastUse = si.lastMainUse = di.lastUse = di.lastMainUse = m_uiSerial;\n    if (di.samples > 1)',
                     '''    if (si.samples != 1 || di.samples != 1 || ((si.aspect|di.aspect)&VK_IMAGE_ASPECT_DEPTH_BIT)) mv::cancel(*this);
    VkCommandBuffer hCmd = MainCmd();
    si.lastUse = si.lastMainUse = di.lastUse = di.lastMainUse = m_uiSerial;
    if (di.samples > 1)''')
    source = replace(source,'        vkCmdCopyImage(hCmd, kSrcImg.image,',
                     '        mv::cancel(*this);\n        vkCmdCopyImage(hCmd, kSrcImg.image,')
    source = replace(source,'            vkCmdBlitImage(hCmd, kSrcImg.image,',
                     '            if (!mv::blit(*this,kSrcImg,eSrcL,di,eDstL,b,bLinear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST))\n                vkCmdBlitImage(hCmd, kSrcImg.image,')
    source = replace(source,'    vkCmdBeginQuery(Frame().main,',
                     '    if (!mv::query(*this,m_hOcclusionPool,uiSlot,true,m_bPreciseOcclusion ? VK_QUERY_CONTROL_PRECISE_BIT : 0))\n        vkCmdBeginQuery(Frame().main,')
    source = factor(source,'HRESULT VulkanDevice::W_StretchRect(', '\n        VkImageCopy c = {};\n',
                    '        mv::cancel(*this);\n        vkCmdCopyImage(hCmd, kSrcImg.image,',
                    'static VkImageCopy copyRegion(VkSurfaceObj* s,VkSurfaceObj* d,const RECT& sr,const RECT& dr)',
                    '\n        const auto c = copyRegion(s,d,sr,dr);')
    source = replace(source,'\n}\n\nHRESULT VulkanDevice::W_StretchRect(',
                     '\n    return c;\n}\n\nHRESULT VulkanDevice::W_StretchRect(')
    return end_query(source)


def draws(source):
    source = include(source,'GrassDepthDraw.inc')
    source = include(source,'MvHooks.h')
    source = include(source,'MvUpload.inc')
    start = source.index('    VkBuffer hUbo = m_kVSConstUpload.buffer;')
    end = source.index('    if (tConst0)',start)
    source = source[:start]+'    VkBuffer hUbo = mv::together(*this);\n    if (!hUbo) return false;\n'+source[end:]
    source = replace(source,'        m_hBoundUboBuffer = hUbo;',
                     '        m_hBoundUboBuffer = hUbo;\n        if (mvContext) mvBoundSet = hSet;')
    source, bindings = re.subn(r'(?m)^([ \t]+)(vkCmd(?:Bind|Set|Push)\w+\()',
                               r'\1if (!mvContext || !mv::recording(*this)) \2',source)
    require(bindings == 21,'unexpected binding commands')
    guard = '    if (!mvContext || !mv::recording(*this)) '
    source = factor(source,'bool VulkanDevice::PrepareDraw(', '    if (bAll || memcmp(&ds.vp,',
                    '    o = ds;\n', 'static void bindDynamic(VkCommandBuffer hCmd, const VulkanDevice::DynState& ds, '
                    'const VulkanDevice::DynState& o, bool bAll)',guard+'bindDynamic(hCmd,ds,o,bAll);',
                    discard_guards=True)
    source = factor(source,'void VulkanDevice::DoDraw(', '    for (uint32_t b = 0; b < 17;)\n',
                    '    m_uiDrawCount++;', 'static void bindStreams(VkCommandBuffer hCmd, uint32_t uiChanged, '
                    'const VkBuffer* ahBuf, const VkDeviceSize* auiOff, const VkDeviceSize* auiStride)',
                    guard+'bindStreams(hCmd,uiChanged,ahBuf,auiOff,auiStride);',discard_guards=True)
    site = '    if (recordDraw(*this, *s_kDraw.ps, k, bIndexed, uiVertexCount, uiFirst, iBaseVertex)) return;'
    source = replace(source, site,site+'\n    if (mvContext && mv::draw(*this,*s_kDraw.vs,*s_kDraw.ps,k,bIndexed,uiVertexCount,uiFirst,iBaseVertex)) return;')
    return seed.hook(source)


def edit(name, source):
    if name in seed.SOURCES:
        return seed.edit(name,source)
    if name == 'VkDevice.h':
        return header(source)
    if name == 'VkDevice.cpp':
        return device(source)
    if name == 'VkResources.cpp':
        return resources(source)
    if name == 'VkDraw.cpp':
        return draws(source)
    if name == 'VkOpenXR.cpp':
        site = '#include "RHI/Vulkan/VkOpenXR.h"'
        source = replace(source,site,site+'\n#include "VkHarnessGuard.h"')
        site = 'void DestroySession()\n{'
        return replace(source,site,site+'''
    // Both shutdown paths run after queue submission has stopped. Releasing
    // the OpenXR slot does not imply completion of the last eye copy.
    if (g_kXr.device && (g_kXr.eyes[0].chain || g_kXr.eyes[1].chain || g_kXr.turned.image))
        VK_CHECK(::paired::checked(vkQueueWaitIdle(g_kXr.device->m_hQueue),"XR shutdown",__FILE__,__LINE__));''')
    if name == 'VkPipelines.cpp':
        site = '    kInfo.layout = m_hPipelineLayout;\n    VkPipeline h = VK_NULL_HANDLE;'
        require(source.count(site) == 2,'unexpected monolithic pipeline')
        return include(source,'MvHooks.h').replace(site,
                       '    if (mv::building) d.rendering.viewMask = 3;\n    kInfo.layout = mv::building ? mv::building : m_hPipelineLayout;\n    VkPipeline h = VK_NULL_HANDLE;',1)
    if name == 'VkProfile.cpp':
        source = include(source,'MvHooks.h')
        source = replace(source,'    m_bLabels = m_pInstance->','    m_bLabels = !mvContext && m_pInstance->')
        site = 'void VulkanDevice::W_BeginEvent(const char* pName)\n{'
        source = replace(source,site,site+'\n    if (mvContext) mv::event(*this,pName);')
        return source+'\n#include "EyeCost.inc"\n#include "MvRecord.inc"\n#include "MvPair.inc"\n#include "MvReplay.inc"\n'
    if name == 'VkFront.cpp':
        source = include(source,'GrassDepth.h')
        source = include(source,'MvEye.h')
        site = 'void VulkanDevice::BeginEvent(const char* pName)\n{'
        source = replace(source,site,site+'\n    if (eye_cost::enabled) eye_cost::section(pName);')
        return replace(source,'    strncpy(ac, pName,','    strncpy(ac, mvContext ? mv_eye::label(pName) : pName,')
    if name.endswith('Stereo.cpp'):
        site = '        apMain->DrawWorld(s_aspEye[s_iEye]);'
        source = replace(source,'#include "VR/Stereo.h"', '#include "VR/Stereo.h"\n#include "RHI/Vulkan/MvEye.h"')
        return replace(source,site,'        mv_eye::current = s_iEye;\n'
                       '        if (eye_cost::enabled) eye_cost::mark(s_iEye,0);\n'+site+
                       '\n        if (eye_cost::enabled) eye_cost::mark(s_iEye,5);\n        mv_eye::current = -1;')
    if name.endswith('RHIConfig.cpp'):
        return source+'\n#include "Vulkan/MvConfig.inc"\n'
    raise ValueError(name)


SECTIONS = {
    'VkDevice.h': ('PrivateGpuImage.inc','struct GpuImage\n','struct GpuBuffer\n'),
    'VkDevice.cpp': ('PrivateLayouts.inc','// ---- images and layouts ','// ---- render targets '),
    'VkResources.cpp': ('PrivateShaderModules.inc','// ---- shaders ---','// ---- queries:'),
    'VkDraw.cpp': ('PrivateSamplers.inc','// ---- samplers ---','// ---- fixed function '),
}


def extract(name, source, changes):
    """Split existing private helpers locally. No fork source enters the adapter."""
    if name not in SECTIONS:
        return source
    header,start,end = SECTIONS[name]
    require(source.count(start)==source.count(end)==1,'ambiguous section '+name)
    a,b = source.index(start),source.index(end)
    require(a<b and source[a:b].count('\n')<=1000,'bad section '+name)
    changes[VK/header] = source[a:b]
    return source[:a]+f'#include "{header}"\n'+source[b:]


def publish(changes,manifest):
    require(not manifest.is_symlink(),'unexpected manifest link')
    previous = json.loads(manifest.read_text()) if manifest.exists() else {}
    hashes = {}
    for path, data in changes.items():
        require(not path.is_symlink(),'unexpected adapter link')
        hashes[path.name] = hashlib.sha256(data.encode()).hexdigest()
        if not path.exists():
            continue
        current = hashlib.sha256(path.read_bytes()).hexdigest()
        original = BASE/path.name
        clean = path.name in {Path(n).name for n in SOURCES} and path.read_bytes()==original.read_bytes()
        require(clean or current in (previous.get(path.name),hashes[path.name]),
                'private source changed outside the adapter: '+path.name)
    for path, data in changes.items():
        if not path.exists() or path.read_text()!=data:
            path.write_text(data)
    manifest.write_text(json.dumps(hashes,sort_keys=True)+'\n')


def install(count=False):
    require(ROOT.resolve()==ROOT and VK.resolve()==VK and BASE.resolve()==BASE,'private folder required')
    BASE.mkdir(exist_ok=True)
    changes = {}
    for name, prefix in SOURCES.items():
        dest = (VK/name).resolve()
        require(dest.is_relative_to(ROOT/'fork/src') and dest.is_file() and not (VK/name).is_symlink(),name)
        backup = BASE/dest.name
        require(not backup.is_symlink(),'unexpected backup')
        original = backup if backup.exists() else dest
        require(hashlib.sha256(original.read_bytes()).hexdigest().startswith(prefix),'unexpected fork source: '+name)
        if original == dest:
            shutil.copyfile(dest,backup)
        old = backup.read_text()
        if name in counters.SOURCES:
            updated = counters.instrument(name,old) if count else old
        else:
            updated = extract(name,edit(name,old),changes)
        if old.count('\n') > 1000:
            require(updated.count('\n') < old.count('\n'),'large file grew: '+name)
        changes[dest] = updated
    for name in FILES:
        require(not (VK/name).is_symlink(),'unexpected hook link')
        data = (HERE/name).read_text()
        changes[VK/name] = counters.instrument(name,data) if count and name=='GrassDepthDraw.inc' else data
    publish(changes,BASE/'applied.json')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--depth-count',action='store_true',help='diagnostic binary for depth-near-count only')
    install(parser.parse_args().depth_count)
