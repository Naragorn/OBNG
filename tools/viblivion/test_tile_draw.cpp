// Execute the worker adapter against recording Vulkan stubs.
#include "TileLogic.h"
#include "ShaderPairLogic.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>

struct VkRect2D { struct { int32_t x,y; } offset; struct { uint32_t width,height; } extent; };
static VkRect2D rect;
static unsigned draws, scissors;
static void vkCmdSetScissor(int cmd,int first,int count,const VkRect2D* sc) {
    assert(cmd==9 && !first && count==1);
    rect=*sc;
    ++scissors;
}
static void vkCmdDrawIndexed(int cmd,unsigned count,int instances,unsigned first,int base,int index) {
    assert(cmd==9 && count==6840 && instances==1 && !first && !base && !index);
    assert(rect.extent.width && rect.extent.height && rect.extent.width<=512 && rect.extent.height<=512);
    ++draws;
}

enum { D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHAFUNC,D3DRS_ALPHAREF,
       D3DRS_FOGENABLE,D3DRS_FOGTABLEMODE,States };
constexpr unsigned D3DCMP_GREATER=5;
namespace vegetation {
unsigned phase() { return 0; }
bool proof() { return false; }
}
namespace benchalpha {
static bool original;
bool generic() { return original; }
}
namespace benchgeo { enum class Shader { GrassVS,GrassPS,Unknown }; }
struct ShaderModule { benchgeo::Shader bench{benchgeo::Shader::GrassPS}; uint64_t hash{}; };
struct PipelineKey { unsigned samples{1}; };
struct Vertex { ShaderModule m_kModule{benchgeo::Shader::GrassVS}; };
struct VulkanDevice {
    struct FrameData { int main{9}; } frame;
    FrameData& Frame() { return frame; }
    struct { VkRect2D sc{{0,0},{4036,3376}}; bool depthWrite{true},depthTest{true},stencilTest{}; } m_kDyn;
    struct { unsigned draws{},verts{}; } m_kProf;
    uint64_t m_uiPresents{},m_uiDrawCount{};
    unsigned m_uiFrameDraws{},m_iCategory{},m_adwRS[States]{1,1,5};
    bool m_bProfGpu{},m_bDynValid{true};
    Vertex* m_pVS{};
    int m_apRT[2]{};
    grasstile::Register m_afVSConstF[256]{};
    std::vector<int> m_kActiveQueries;
};
static unsigned ActivePairPass() { return 406; }
#include "TileDraw.inc"

int main() {
    Vertex vs;
    VulkanDevice base;
    base.m_pVS=&vs;
    base.m_afVSConstF[12][3]=80;
    auto run=[](auto& d, unsigned samples=1) {
        return tiles::dispatch(d,{},PipelineKey{samples},true,6840,0,0,512);
    };
    for (unsigned i=0; i<10; ++i) {
        auto d=base;
        if (i==0) d.m_kActiveQueries.push_back(1);
        if (i==1) d.m_kDyn.sc.offset.x=2;
        if (i==2) d.m_bDynValid=false;
        if (i==3) d.m_kDyn.stencilTest=true;
        if (i==4) d.m_pVS=nullptr;
        if (i==5) d.m_adwRS[D3DRS_ALPHABLENDENABLE]=0;
        if (i==6) d.m_apRT[1]=1;
        if (i==7) d.m_afVSConstF[12][3]=1050;
        benchalpha::original=i==8;
        assert(!run(d,i==9?4:1) && !d.m_uiDrawCount && !draws && !scissors);
    }
    assert(run(base) && draws==56 && scissors==57 && rect.extent.width==4036 && rect.extent.height==3376);
    assert(base.m_uiDrawCount==55 && base.m_uiFrameDraws==55);
    assert(base.m_kProf.draws==55 && base.m_kProf.verts==55*6840);
}
