// The fork targets Vulkan 1.2. Use the optional EXT path only when
// the device explicitly allows a required fragment subgroup size of 32.
static bool enableWave(VkPhysicalDevice gpu, VkPhysicalDeviceVulkan12Features& enabled,
                       const std::vector<VkExtensionProperties>& available,
                       std::vector<const char*>& names,
                       VkPhysicalDeviceSubgroupSizeControlFeaturesEXT& feature) {
    if (!::vegetation::waveGrass() && !::vegetation::waveLeaves()) return false;
    const char* name = VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME;
    bool supported = false;
    for (const auto& entry : available) supported |= !strcmp(entry.extensionName, name);
    if (!supported) return false;
    VkPhysicalDeviceSubgroupSizeControlPropertiesEXT limits{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props.pNext = &limits;
    vkGetPhysicalDeviceProperties2(gpu, &props);
    if (!(limits.requiredSubgroupSizeStages & VK_SHADER_STAGE_FRAGMENT_BIT) ||
        limits.minSubgroupSize > 32 || limits.maxSubgroupSize < 32) return false;
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &feature;
    vkGetPhysicalDeviceFeatures2(gpu, &query);
    if (!feature.subgroupSizeControl) return false;
    feature.computeFullSubgroups = VK_FALSE;
    feature.pNext = enabled.pNext;
    enabled.pNext = &feature;
    for (const auto* existing : names) if (!strcmp(existing, name)) return true;
    names.push_back(name);
    return true;
}
