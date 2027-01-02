"""Instrument the two physical draws in a separate private counter build."""
from guarded_overlay import replace

SOURCES = {'FragmentStats.inc':'1c4e6b781419d', 'GeometryFront.inc':'e23a9d551c969',
           'ShaderPairs.inc':'8b584bd850b48'}

# The engine's dynamic-state shadow stays unchanged across both Vulkan
# commands. Report their physical blend, depth-write and depth-compare bits.
STAGE = """
void grassStage(VulkanDevice& d, uint32_t count, uint32_t first, int32_t base, unsigned mode) {
    if (!queries.out || !eligible(d,406) || replay().id || mode<3 || mode>5) std::abort();
    countDraw(d,true,count,first,base,mode);
    auto& slot=queries.slots[d.m_uiFrame];
    auto& bits=slot.rows[slot.used-1].state;
    if (mode==3) bits&=~8u;
    if (mode==4) bits=(bits & ~0x72u) | (uint32_t(VK_COMPARE_OP_EQUAL)<<4);
}
"""

# checkOpaque already recorded the selected logical draw. Only the reference
# still needs a physical submission. Never execute a third draw for the trial.
SELECTED = """    if (::grassopaque::workerMode) {
        if (!::grassdepth::nearOnly() || !::vegetation::probe() || !::grassopaque::recorded) std::abort();
        if (::grassopaque::workerMode==1) fragment::grassStage(d,count,first,base,5);
        else if (::grassopaque::workerMode!=5) std::abort();
        return true;
    }
"""


def instrument(name,source):
    if name=='GeometryFront.inc':
        # The regular depth comparison would replay additional commands.
        return replace(source,'!::grassorder::enabled() && replayDepth(',
                       '!::grassorder::enabled() && !::grassdepth::nearOnly() && replayDepth(')
    if name=='FragmentStats.inc':
        return replace(source,'} // namespace fragment',STAGE+'} // namespace fragment')
    if name=='ShaderPairs.inc':
        site='    static const auto edge = ::vegetation::tileEdge();'
        return replace(source,site,SELECTED+site)
    if name=='GrassDepthDraw.inc':
        site='    vkCmdDrawIndexed(cmd,count,1,first,base,0);'
        first,middle,last=source.split(site)
        first=replace(first,'        ++counts.rejected;', '        std::abort();')
        return ('namespace rhi::vk::fragment { void grassStage(VulkanDevice&,uint32_t,uint32_t,int32_t,unsigned); }\n'
                +first+'    fragment::grassStage(d,count,first,base,3);'+middle+
                '    fragment::grassStage(d,count,first,base,4);'+last)
    raise ValueError(name)
