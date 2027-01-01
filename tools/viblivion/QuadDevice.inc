// Device creation only. The private fork pins Vulkan header 243. These two
// feature structures use the extension ABI checked against registry 363.
struct QuadFeature {
    VkStructureType sType;
    void* pNext{};
    VkBool32 enabled{};
};
static_assert(offsetof(QuadFeature, pNext) == sizeof(void*));
static_assert(offsetof(QuadFeature, enabled) == 2*sizeof(void*));
static_assert(sizeof(QuadFeature) == 3*sizeof(void*));

#include "WaveDevice.inc"
struct VegetationFeatures {
    VkPhysicalDeviceSubgroupSizeControlFeaturesEXT wave{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES_EXT};
    VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT demote{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES_EXT};
    VkPhysicalDeviceShaderEarlyAndLateFragmentTestsFeaturesAMD dual{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_EARLY_AND_LATE_FRAGMENT_TESTS_FEATURES_AMD};
    QuadFeature quad{static_cast<VkStructureType>(1000235000)};
    QuadFeature reconverge{static_cast<VkStructureType>(1000434000)};
};

static bool enableDual(VkPhysicalDevice gpu, VkPhysicalDeviceVulkan12Features& enabled,
                       const std::vector<VkExtensionProperties>& available,
                       std::vector<const char*>& names, VegetationFeatures& features) {
    if (!::vegetation::dualDepth()) return false;
    const char* name = VK_AMD_SHADER_EARLY_AND_LATE_FRAGMENT_TESTS_EXTENSION_NAME;
    bool supported = false;
    for (const auto& entry : available) supported |= !strcmp(entry.extensionName, name);
    if (!supported) return false;
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &features.dual;
    vkGetPhysicalDeviceFeatures2(gpu, &query);
    if (!features.dual.shaderEarlyAndLateFragmentTests) return false;
    features.dual.pNext = enabled.pNext;
    enabled.pNext = &features.dual;
    for (const auto* existing : names) if (!strcmp(existing, name)) return true;
    names.push_back(name);
    return true;
}

static bool enableQuad(VkPhysicalDevice gpu, VkPhysicalDeviceVulkan12Features& enabled,
                       const std::vector<VkExtensionProperties>& available,
                       std::vector<const char*>& names, VegetationFeatures& features) {
    if (!::vegetation::quad()) return false;
    const char* required[] = {"VK_KHR_shader_quad_control", "VK_KHR_shader_maximal_reconvergence"};
    for (auto name : required) {
        bool supported = false;
        for (const auto& entry : available) supported |= !strcmp(entry.extensionName, name);
        if (!supported) return false;
    }
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &features.quad;
    features.quad.pNext = &features.reconverge;
    vkGetPhysicalDeviceFeatures2(gpu, &query);
    if (!features.quad.enabled || !features.reconverge.enabled) return false;
    features.reconverge.pNext = enabled.pNext;
    enabled.pNext = &features.quad;
    for (auto name : required) {
        bool found = false;
        for (const auto* existing : names) found |= !strcmp(existing, name);
        if (!found) names.push_back(name);
    }
    return true;
}

static void enableVegetation(VulkanDevice& d, VkPhysicalDeviceVulkan12Features& enabled,
                             const std::vector<VkExtensionProperties>& available,
                             std::vector<const char*>& names, VegetationFeatures& features) {
    openxr::AddDeviceExtensions(available, names);
    d.m_bBenchWave = enableWave(d.m_hPhysical, enabled, available, names, features.wave);
    d.m_bBenchDemote = enableDemote(d.m_hPhysical, enabled, available, names, features.demote);
    d.m_bBenchQuad = enableQuad(d.m_hPhysical, enabled, available, names, features);
    d.m_bBenchDual = enableDual(d.m_hPhysical, enabled, available, names, features);
}
