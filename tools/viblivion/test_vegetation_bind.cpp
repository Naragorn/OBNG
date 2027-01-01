// Run the actual private module selector with a minimal worker and no Vulkan calls.
#include "AlphaMode.h"
#include "WaveKey.h"
#include "FogLogic.h"
#include "ShaderPairLogic.h"
#include "VegetationFlags.h"
#include <cassert>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

using DWORD = std::uint32_t;
using VkShaderModule = std::uintptr_t;
enum { D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC, D3DRS_ALPHAREF,
       D3DRS_FOGENABLE, D3DRS_FOGTABLEMODE, Count };

struct PipelineKey { VkShaderModule ps{}; unsigned samples{1}, alphaTest{}; };
struct ShaderModule {
    VkShaderModule module{42}, benchOriginal{24};
    bool benchFog{}, benchWave{};
    uint64_t hash{};
};
struct VulkanDevice {
    struct { uint64_t verts{}; } m_kProf;
    uint64_t m_uiPresents{};
    int m_iCategory{};
    bool m_bProfGpu{};
    DWORD m_adwRS[Count]{};
};

namespace benchalpha { bool enabled() { return false; } }
namespace vegetation {
bool masked = false;
bool maskCoverage() { return masked; }
bool dual = true, readback = false, measuring = false;
unsigned trial{};
bool dualDepth() { return dual; }
bool proof() { return readback; }
bool coverage() { return measuring; }
bool probe() { return false; }
unsigned phase() { return trial; }
}
namespace fragment {
struct Replay { unsigned mode; };
Replay replay() { return {1}; }
bool measure(VulkanDevice&,bool,uint32_t,uint32_t,int32_t) { return false; }
}
namespace coverage {
bool measure(VulkanDevice&,uint64_t,const PipelineKey&,bool,uint32_t,uint32_t,int32_t) { return false; }
}
unsigned ActivePairPass() { return 0; }
#include "VegetationBind.inc"

static PipelineKey choose(unsigned samples, ShaderModule shader = {}) {
    PipelineKey key;
    key.samples = samples;
    DWORD states[Count]{};
    states[D3DRS_ALPHATESTENABLE] = 1;
    states[D3DRS_ALPHAFUNC] = 5;
    setVegetation(key, shader, states, 1, true);
    return key;
}

static void refuses(bool proof, bool paired, bool missingOriginal) {
    auto child = fork();
    assert(child >= 0);
    if (!child) {
        std::signal(SIGABRT, [](int) { _exit(41); });
        vegetation::readback = proof;
        vegetation::trial = paired ? 1 : 0;
        benchalpha::generic() = missingOriginal;
        ShaderModule shader;
        if (missingOriginal) shader.benchOriginal = 0;
        choose(missingOriginal ? 1 : 4, shader);
        _exit(1);
    }
    int status{};
    assert(waitpid(child,&status,0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 41);
}

int main() {
    using namespace vegetation;
    assert(choose(1).ps == 42 && choose(1).alphaTest == 1);
    for (unsigned samples : {2,4,8}) assert(choose(samples).ps == 24);
    ShaderModule unmodified;
    unmodified.benchOriginal = 0;
    assert(choose(4,unmodified).ps == unmodified.module);
    refuses(true,false,false);
    refuses(false,true,false);
    refuses(true,false,true);
    trial = 1;
    assert(choose(1).ps == 24);
    trial = 2;
    assert(choose(1).ps == 42);
    trial = 0;
    benchalpha::generic() = true;
    assert(choose(1).ps == 24);
    benchalpha::generic() = false;
    dual = false;
    masked = true;
    assert(choose(1).ps == 42 && choose(4).ps == 24);
    refuses(true,false,false);
    masked = false;
    unmodified.benchWave = true;
    assert(choose(1,unmodified).alphaTest == 129 && choose(4,unmodified).alphaTest == 1);
    trial = 1;
    assert(choose(1,unmodified).alphaTest == 1);
    trial = 2;
    assert(choose(1,unmodified).alphaTest == 129);
    trial = 0;
    benchalpha::generic() = true;
    assert(choose(1,unmodified).alphaTest == 1);
    benchalpha::generic() = false;
    assert(choose(4).ps == 42);
    measuring = true;
    assert(choose(1).alphaTest == 0);
    VulkanDevice d;
    assert(!recordDraw(d, {}, {}, true, 12, 0, 0) && d.m_kProf.verts == 12);
}
