// Run the actual Vulkan command adapter against recording stubs.
#include "GrassDepth.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>
using VkPipeline = unsigned;
using VkShaderModule = unsigned;
enum : unsigned { VK_NULL_HANDLE, VK_TRUE, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_LESS_OR_EQUAL,
                  VK_PIPELINE_BIND_POINT_GRAPHICS, VK_FALSE=0 };
namespace grassdepth {
static bool exact{};
bool equal() { return exact; }
}
struct PipelineKey {
    unsigned ps{2},blendEnable{1},samples{1},writeMask[4]{7,1,1,1};
    bool operator<(const PipelineKey& rhs) const { return ps<rhs.ps; }
};
struct ShaderModule { unsigned module{2},seed{3},benchOriginal{}; };
struct VulkanDevice {
    struct FrameData { int main{9}; } frame;
    FrameData& Frame() { return frame; }
    struct {
        unsigned depthOp{VK_COMPARE_OP_LESS_OR_EQUAL};
        bool depthTest{true},depthWrite{true},biasEnable{},stencilTest{};
    } m_kDyn;
    struct { unsigned pipelinesCreated{},draws{},verts{},pipelineBinds{}; } m_kProf;
    struct { unsigned maxPipelines{}; } m_kLimits;
    std::map<PipelineKey,VkPipeline> m_kPipelines;
    std::vector<unsigned> m_kActiveQueries;
    void* mvContext{};
    bool m_bDynValid{true},broken{};
    unsigned m_hBoundPipeline{41},m_uiDrawCount{},m_uiFrameDraws{};
    VkPipeline CreateMonolithicPipeline(const PipelineKey& k) {
        assert(k.ps==3 && !k.blendEnable);
        for (auto mask:k.writeMask) assert(!mask);
        return broken ? 0u : 42u;
    }
};

static std::string calls;
static void vkCmdBindPipeline(int cmd,unsigned type,unsigned pipeline) {
    assert(cmd==9 && type==VK_PIPELINE_BIND_POINT_GRAPHICS && (pipeline==41 || pipeline==42));
    calls+=pipeline==41 ? 'C' : 'S';
}
static void vkCmdDrawIndexed(int cmd,unsigned count,unsigned copies,unsigned first,int base,unsigned instance) {
    assert(cmd==9 && count==6840 && copies==1 && !first && !base && !instance);
    calls+='D';
}
static void vkCmdSetDepthCompareOp(int cmd,unsigned op) {
    assert(cmd==9 && (op==VK_COMPARE_OP_EQUAL || op==VK_COMPARE_OP_LESS_OR_EQUAL));
    calls+=op==VK_COMPARE_OP_EQUAL ? '=' : '<';
}
static void vkCmdSetDepthWriteEnable(int cmd,unsigned write) {
    assert(cmd==9);
    calls+=write ? '1' : '0';
}
#include "GrassDepthDraw.inc"

int main() {
    VulkanDevice d;
    ShaderModule m;
    PipelineKey key;
    auto run=[&] {
        calls.clear();
        return rhi::vk::depthtrial::seed(d,m,key,true,6840,0,0);
    };
    grassdepth::exact=true;
    d.broken=true;
    assert(!run() && calls.empty() && d.m_kPipelines.empty());
    d.broken=false;
    assert(run() && calls=="SDC=0D1<");
    assert(d.m_kProf.draws==1 && d.m_kProf.verts==6840 && d.m_kProf.pipelineBinds==2);
    assert(d.m_uiFrameDraws==1 && d.m_uiDrawCount==1 && d.m_hBoundPipeline==41);
    assert(key.ps==2 && key.blendEnable && key.writeMask[0]==7);
    d.m_kLimits.maxPipelines=1;
    assert(run() && calls=="SDC=0D1<" && d.m_kProf.pipelinesCreated==2);
    grassdepth::exact=false;
    assert(!run() && calls=="SDC");
    grassdepth::exact=true;
    d.m_bDynValid=false;
    assert(!run() && calls.empty());
    d.m_bDynValid=true;
    m.benchOriginal=99;
    assert(!run() && calls.empty());
    m.benchOriginal=0;
    d.m_kActiveQueries.push_back(1);
    assert(!run() && calls.empty());
    d.m_kActiveQueries.clear();
    m.seed=4;
    assert(!run() && calls.empty() && d.m_kPipelines.size()==1);
    assert(d.m_uiDrawCount==3 && d.m_kProf.pipelineBinds==6);
}
