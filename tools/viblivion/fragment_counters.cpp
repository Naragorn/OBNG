#include <vulkan/vulkan.h>
#include <cstdio>
#include <vector>

int main() {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    VkInstance instance{};
    if (vkCreateInstance(&ci, nullptr, &instance) != VK_SUCCESS) return 1;
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR>(
        vkGetInstanceProcAddr(instance, "vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR"));
    uint32_t count = 1;
    VkPhysicalDevice gpu{};
    if (!enumerate || vkEnumeratePhysicalDevices(instance, &count, &gpu) != VK_SUCCESS || !count) return 2;
    if (enumerate(gpu, 0, &count, nullptr, nullptr) != VK_SUCCESS) return 3;
    std::vector<VkPerformanceCounterKHR> types(count, {VK_STRUCTURE_TYPE_PERFORMANCE_COUNTER_KHR});
    std::vector<VkPerformanceCounterDescriptionKHR> desc(count, {VK_STRUCTURE_TYPE_PERFORMANCE_COUNTER_DESCRIPTION_KHR});
    if (enumerate(gpu, 0, &count, types.data(), desc.data()) != VK_SUCCESS) return 4;
    for (unsigned i = 0; i < count; ++i)
        printf("%u %u %s: %s\n", i, types[i].scope, desc[i].name, desc[i].description);
    vkDestroyInstance(instance, nullptr);
}
