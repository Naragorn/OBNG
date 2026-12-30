#pragma once
// Linux test executable only. A lost device cannot signal outstanding frame
// progress. Do not run game exit handlers that drain that same queue.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <vulkan/vulkan.h>

namespace paired {
inline VkResult checked(VkResult result, const char* operation, const char* file, int line) {
    if (result != VK_ERROR_DEVICE_LOST) return result;
    char message[768];
    const int n = std::snprintf(message, sizeof(message), "VK_ERROR_DEVICE_LOST at %.256s:%d (%.384s)\n",
                                file, line, operation);
    if (n > 0 && static_cast<size_t>(n) < sizeof(message)) {
        const auto written = ::write(STDERR_FILENO, message, static_cast<size_t>(n));
        (void)written;
    }
    std::_Exit(86);
}

inline bool report(VkResult result, const char* operation, const char* file, int line) {
    checked(result, operation, file, line);
    static std::atomic<unsigned> messages{};
    return messages.fetch_add(1, std::memory_order_relaxed) < 50;
}

inline bool linear(VkPhysicalDevice device, VkFormat format, bool same) {
    if (same) return false;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(device, format, &properties);
    return (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
}

// Both callbacks are called with the backend's validation mutex held.
inline bool dirty = true;

inline bool needsSummary() {
    const bool update = dirty;
    dirty = false;
    return update;
}
} // namespace paired
