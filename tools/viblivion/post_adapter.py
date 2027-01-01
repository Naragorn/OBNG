"""Add an opt-in draw timer for native post and other categories."""
from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace

HOOKS=(
    ('#include "SceneTrace.inc"', '#include "PostTrace.inc"'),
    ('    if (m_bProfGpu) sceneTrace.open();', '    if (m_bProfGpu) posttrace::openTrace();'),
    ('    sceneTrace.mark(m_uiFrame, s.used);', '    posttrace::reset(m_uiFrame,s.used);'),
    ('        r.gpuTotal += ms;', '        posttrace::record(uiSlot,i,s.frame,s.category[i],ms);'),
)


def profiler(body, enabled):
    if '#include "PostTrace.inc"' in body:
        for original,addition in HOOKS:
            body=replace(body,original+'\n'+addition,original)
    require('posttrace::' not in body,'stale post timestamps')
    if enabled:
        for original,addition in HOOKS:
            body=replace(body,original,original+'\n'+addition)
    return body


def install(files,vk,enabled):
    current=files.get('VkProfile.cpp')
    if current is None:
        current=(vk/'VkProfile.cpp').read_text()
    files['VkProfile.cpp']=profiler(current,enabled)
    if not enabled:
        return
    files['PostTrace.inc']=(HERE/'PostTrace.inc').read_text()
    files['VegetationFlags.h']+='\nnamespace postbench { bool enabled(); }\n'
    files['VegetationConfig.inc']+='''
namespace postbench {
static SettingT<INISettingCollection> trace("bBenchPostTrace:Display", false);
bool enabled() { return trace.uValue.b; }
}
'''
    site='static inline bool recordDraw('
    declaration='namespace posttrace { bool draw(VulkanDevice&, uint64_t, bool, uint32_t, uint32_t, int32_t); }\n'
    body=replace(files['ShaderPairs.inc'],site,declaration+site)
    site='    if (!d.m_bProfGpu) return false;'
    files['ShaderPairs.inc']=replace(body,site,site+'''
    if ((d.m_iCategory==3 || d.m_iCategory==4) && posttrace::draw(d,shader.hash,indexed,count,first,base))
        return true;''')
