// Private harness, one device. The enable structure remains alive through
// vkCreateDevice. Shader jobs start only after feature negotiation.
static bool enableDemote(VkPhysicalDevice gpu, VkPhysicalDeviceVulkan12Features& enabled,
                         const std::vector<VkExtensionProperties>& available,
                         std::vector<const char*>& names,
                         VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT& feature) {
    if (!::vegetation::grass()) return false;
    const char* name = VK_EXT_SHADER_DEMOTE_TO_HELPER_INVOCATION_EXTENSION_NAME;
    bool supported = false;
    for (const auto& entry : available) supported |= !strcmp(entry.extensionName, name);
    if (!supported) return false;
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &feature;
    vkGetPhysicalDeviceFeatures2(gpu, &query);
    if (!feature.shaderDemoteToHelperInvocation) return false;
    feature.pNext = enabled.pNext;
    enabled.pNext = &feature;
    for (const auto* existing : names) if (!strcmp(existing, name)) return true;
    names.push_back(name);
    return true;
}
#include "QuadDevice.inc"
