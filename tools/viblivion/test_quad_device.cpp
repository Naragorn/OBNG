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
    bool m_bBenchDemote{}, m_bBenchQuad{};
};
namespace vegetation {
bool requested{};
bool quad() { return requested; }
}
namespace openxr {
int calls;
void AddDeviceExtensions(const std::vector<VkExtensionProperties>&, std::vector<const char*>&) { ++calls; }
}

static bool supported, reconverges;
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

int main() {
    for (unsigned i=0; i<128; ++i) check(i);
}
