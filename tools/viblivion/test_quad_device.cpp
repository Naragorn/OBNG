// Exercise feature negotiation without a Vulkan queue, including the
// existing pNext chain and the two required extension names.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <vector>

struct VulkanDevice {
    VkPhysicalDevice m_hPhysical{};
    bool m_bBenchWave{}, m_bBenchDemote{}, m_bBenchQuad{}, m_bBenchDual{};
};
namespace vegetation {
bool requested{}, requestDual{}, smallGrass{}, smallLeaves{};
bool waveGrass() { return smallGrass; }
bool waveLeaves() { return smallLeaves; }
bool dualDepth() { return requestDual; }
bool quad() { return requested; }
}
namespace openxr {
int calls;
void AddDeviceExtensions(const std::vector<VkExtensionProperties>&, std::vector<const char*>&) { ++calls; }
}

static bool supported, reconverges, supportsDual;
static unsigned waveFlags;
static void vkGetPhysicalDeviceProperties2(VkPhysicalDevice, VkPhysicalDeviceProperties2* query) {
    auto* props = static_cast<VkPhysicalDeviceSubgroupSizeControlPropertiesEXT*>(query->pNext);
    assert(props->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES_EXT);
    props->requiredSubgroupSizeStages = waveFlags & 8 ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_COMPUTE_BIT;
    props->minSubgroupSize = waveFlags & 16 ? 32 : 64;
    props->maxSubgroupSize = waveFlags & 32 ? 64 : 16;
}
static void vkGetPhysicalDeviceFeatures2(VkPhysicalDevice, VkPhysicalDeviceFeatures2*);
static bool enableDemote(VkPhysicalDevice, VkPhysicalDeviceVulkan12Features&,
                         const std::vector<VkExtensionProperties>&, std::vector<const char*>&,
                         VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT&) { return true; }
#include "QuadDevice.inc"

#ifdef VK_KHR_shader_quad_control
static_assert(sizeof(QuadFeature) == sizeof(VkPhysicalDeviceShaderQuadControlFeaturesKHR));
static_assert(offsetof(QuadFeature, enabled) == offsetof(VkPhysicalDeviceShaderQuadControlFeaturesKHR, shaderQuadControl));
static_assert(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_QUAD_CONTROL_FEATURES_KHR == 1000235000);
static_assert(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_MAXIMAL_RECONVERGENCE_FEATURES_KHR == 1000434000);
#endif

static void vkGetPhysicalDeviceFeatures2(VkPhysicalDevice, VkPhysicalDeviceFeatures2* query) {
    const auto* header = static_cast<const VkBaseOutStructure*>(query->pNext);
    if (header->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_EARLY_AND_LATE_FRAGMENT_TESTS_FEATURES_AMD) {
        auto* feature = static_cast<VkPhysicalDeviceShaderEarlyAndLateFragmentTestsFeaturesAMD*>(query->pNext);
        assert(!feature->pNext);
        feature->shaderEarlyAndLateFragmentTests = supportsDual;
        return;
    }
    if (header->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES_EXT) {
        auto* feature = static_cast<VkPhysicalDeviceSubgroupSizeControlFeaturesEXT*>(query->pNext);
        feature->subgroupSizeControl = !!(waveFlags & 64);
        feature->computeFullSubgroups = VK_TRUE;
        return;
    }
    auto* a = static_cast<QuadFeature*>(query->pNext);
    assert(a && a->sType == 1000235000);
    auto* b = static_cast<QuadFeature*>(a->pNext);
    assert(b && b->sType == 1000434000 && !b->pNext);
    a->enabled = supported;
    b->enabled = reconverges;
}

static void check(unsigned combination) {
    vegetation::requested = combination & 1;
    supported = combination & 2;
    reconverges = combination & 4;
    std::vector<VkExtensionProperties> available;
    std::vector<const char*> names;
    const char* needed[] = {"VK_KHR_shader_quad_control", "VK_KHR_shader_maximal_reconvergence"};
    for (unsigned i=0; i<2; ++i) {
        if (combination & (8u<<i)) {
            VkExtensionProperties item{};
            std::strcpy(item.extensionName, needed[i]);
            available.push_back(item);
        }
        if (combination & (32u<<i)) names.push_back(needed[i]);
    }
    const auto old = names.size();
    VkPhysicalDeviceVulkan12Features chain{};
    int existing{};
    chain.pNext = &existing;
    VulkanDevice d;
    VegetationFeatures features;
    const int calls = openxr::calls;
    enableVegetation(d, chain, available, names, features);
    assert(openxr::calls == calls+1 && d.m_bBenchDemote);
    assert(d.m_bBenchQuad == ((combination & 31) == 31));
    if (d.m_bBenchQuad) {
        assert(names.size() == 2 && std::strcmp(names[0],names[1]));
        assert(chain.pNext == &features.quad && features.quad.pNext == &features.reconverge);
        assert(features.reconverge.pNext == &existing);
    } else assert(chain.pNext == &existing && names.size() == old);
}

static void checkDual(unsigned flags) {
    vegetation::requestDual = flags & 1;
    supportsDual = flags & 2;
    vegetation::requested = supported = reconverges = (flags & 16) != 0;
    const char* name = VK_AMD_SHADER_EARLY_AND_LATE_FRAGMENT_TESTS_EXTENSION_NAME;
    std::vector<const char*> names;
    std::vector<VkExtensionProperties> available;
    auto add = [&](const char* n) {
        VkExtensionProperties item{};
        std::strcpy(item.extensionName, n);
        available.push_back(item);
    };
    if (flags & 4) add(name);
    if (flags & 8) names.push_back(name);
    if (vegetation::requested) {
        add("VK_KHR_shader_quad_control");
        add("VK_KHR_shader_maximal_reconvergence");
    }
    VkPhysicalDeviceVulkan12Features chain{};
    int existing{};
    chain.pNext = &existing;
    VulkanDevice d;
    VegetationFeatures features;
    enableVegetation(d, chain, available, names, features);
    assert(d.m_bBenchDual == ((flags & 7) == 7));
    assert(d.m_bBenchQuad == vegetation::requested);
    unsigned copies = 0;
    for (auto item : names) copies += !std::strcmp(item, name);
    assert(copies == unsigned(d.m_bBenchDual || (flags & 8)));
    void* next = chain.pNext;
    if (d.m_bBenchDual) {
        assert(next == &features.dual);
        next = features.dual.pNext;
    }
    if (d.m_bBenchQuad) {
        assert(next == &features.quad && features.quad.pNext == &features.reconverge);
        next = features.reconverge.pNext;
    }
    assert(next == &existing);
}

#include "WaveKey.h"
#include "WaveStage.inc"

static void checkWave(unsigned flags) {
    vegetation::requested = vegetation::requestDual = false;
    vegetation::smallGrass = flags & 1;
    vegetation::smallLeaves = flags & 2;
    waveFlags = flags;
    const auto* name = VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME;
    std::vector<const char*> names;
    if (flags & 128) names.push_back(name);
    std::vector<VkExtensionProperties> available;
    VkExtensionProperties item{};
    std::strcpy(item.extensionName, name);
    if (flags & 4) available.push_back(item);
    VkPhysicalDeviceVulkan12Features chain{};
    int existing{};
    chain.pNext = &existing;
    VulkanDevice d;
    VegetationFeatures features;
    enableVegetation(d, chain, available, names, features);
    assert(d.m_bBenchWave == ((flags & 3) && (flags & 124) == 124));
    assert(names.size() == unsigned(d.m_bBenchWave || (flags & 128)));
    if (d.m_bBenchWave) {
        assert(chain.pNext == &features.wave && features.wave.pNext == &existing);
        assert(features.wave.subgroupSizeControl && !features.wave.computeFullSubgroups);
    } else assert(chain.pNext == &existing);
    for (bool original : {false,true}) for (unsigned samples : {0,1,2}) {
        VkPipelineShaderStageCreateInfo stage{};
        stage.pNext = &existing;
        WaveStage storage{};
        const auto key = wave::key(flags & 63, d.m_bBenchWave, original, samples);
        assert(storage.bind(stage, key) == int(flags & 63));
        if (d.m_bBenchWave && !original && samples <= 1) {
            assert(stage.pNext == &storage.request && storage.request.pNext == &existing);
            assert(storage.request.requiredSubgroupSize == 32);
        } else assert(stage.pNext == &existing);
    }
}

int main() {
    for (unsigned i=0; i<128; ++i) check(i);
    for (unsigned i=0; i<32; ++i) checkDual(i);
    for (unsigned i=0; i<256; ++i) checkWave(i);
}
