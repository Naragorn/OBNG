#include "GrassDepth.h"
namespace rhi::vk::depthtrial {
struct Counts {
    uint64_t drawn{}, rejected{}, equal{};
    ~Counts() {
        if (drawn || rejected)
            std::fprintf(stderr,"DepthSeed drawn=%llu rejected=%llu\n",
                         static_cast<unsigned long long>(drawn),static_cast<unsigned long long>(rejected));
        if (equal) std::fprintf(stderr,"DepthEqual drawn=%llu\n",static_cast<unsigned long long>(equal));
    }
};
static Counts counts;

static VkPipeline seedPipeline(VulkanDevice& d, PipelineKey key, VkShaderModule seed) {
    key.ps = seed;
    key.blendEnable = 0;
    for (auto& mask : key.writeMask) mask=0;
    auto it = d.m_kPipelines.find(key);
    if (it!=d.m_kPipelines.end()) return it->second;
    if (d.m_kLimits.maxPipelines && d.m_kPipelines.size()>=d.m_kLimits.maxPipelines) return VK_NULL_HANDLE;
    auto pipe = d.CreateMonolithicPipeline(key);
    ++d.m_kProf.pipelinesCreated;
    if (pipe) d.m_kPipelines.emplace(key,pipe);
    return pipe;
}

static bool seed(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key,
                 bool indexed,uint32_t count,uint32_t first,int32_t base) {
    const auto& state = d.m_kDyn;
    const grassdepth::State conditions{
        indexed,shader.seed && key.ps==shader.module && !shader.benchOriginal,key.samples<=1,
        d.m_bDynValid && state.depthOp==VK_COMPARE_OP_LESS_OR_EQUAL,
        bool(state.depthTest && state.depthWrite),bool(state.biasEnable),bool(state.stencilTest),
        !d.m_kActiveQueries.empty(),d.mvContext!=nullptr,key.blendEnable && key.writeMask[0]==7
    };
    const auto pipeline = grassdepth::supported(conditions) ? seedPipeline(d,key,shader.seed) : VK_NULL_HANDLE;
    if (!pipeline) {
        ++counts.rejected;
        return false;
    }
    const auto cmd=d.Frame().main;
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    vkCmdDrawIndexed(cmd,count,1,first,base,0);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,d.m_hBoundPipeline);
    ++counts.drawn;
    ++d.m_uiDrawCount;
    ++d.m_uiFrameDraws;
    ++d.m_kProf.draws;
    d.m_kProf.verts+=count;
    d.m_kProf.pipelineBinds+=2;
    if (!grassdepth::equal()) return false;
    // The alpha-only pass has already stored the nearest passing depth.
    // Retain original rejection for ties. Restore state before the next draw.
    vkCmdSetDepthCompareOp(cmd,VK_COMPARE_OP_EQUAL);
    vkCmdSetDepthWriteEnable(cmd,VK_FALSE);
    vkCmdDrawIndexed(cmd,count,1,first,base,0);
    vkCmdSetDepthWriteEnable(cmd,VK_TRUE);
    vkCmdSetDepthCompareOp(cmd,state.depthOp);
    ++counts.equal;
    return true;
}
} // namespace rhi::vk::depthtrial
